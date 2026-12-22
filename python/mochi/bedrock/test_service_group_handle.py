import unittest
import mochi.bedrock.server as mbs
import mochi.bedrock.client as mbc
import mochi.bedrock.spec as spec
import tempfile
import os.path
import json


class TestServiceGroupHandleInit(unittest.TestCase):

    def setUp(self):
        self.tempdir = tempfile.TemporaryDirectory()
        self.groupfile = os.path.join(self.tempdir.name, "group.flock")
        config = {
            "libraries": [
                "libflock-bedrock-module.so"
            ],
            "providers": [{
                "name": "my_group",
                "type": "flock",
                "provider_id" : 1,
                "config": {
                    "bootstrap": "self",
                    "file": self.groupfile,
                    "group": {
                        "type": "static"
                    }
                },
            }]
        }
        self.server = mbs.Server(address="na+sm", config=config)
        self.client = mbc.Client(self.server.margo.engine)

    def tearDown(self):
        self.tempdir.cleanup()
        del self.client
        self.server.finalize()
        del self.server

    def test_make_service_group_handle_from_address(self):
        address = str(self.server.margo.engine.address)
        sgh = self.client.make_service_group_handle([address])
        self.assertIsInstance(sgh, mbc.ServiceGroupHandle)

    def test_make_service_group_handle_from_file(self):
        sgh = self.client.make_service_group_handle_from_flock(self.groupfile)
        self.assertIsInstance(sgh, mbc.ServiceGroupHandle)


class TestServiceGroupHandle(unittest.TestCase):

    def setUp(self):
        self.tempdir = tempfile.TemporaryDirectory()
        self.groupfile = os.path.join(self.tempdir.name, "group.flock")
        config = {
            "libraries": [
                "libflock-bedrock-module.so"
            ],
            "providers": [{
                "name": "my_group",
                "type": "flock",
                "provider_id" : 1,
                "config": {
                    "bootstrap": "self",
                    "file": self.groupfile,
                    "group": {
                        "type": "static"
                    }
                },
                "dependencies": {
                    "pool": "__primary__"
                }
            }]
        }
        self.server = mbs.Server(address="na+sm", config=config)
        self.client = mbc.Client(self.server.margo.engine)
        self.sgh = self.client.make_service_group_handle_from_flock(self.groupfile)

    def tearDown(self):
        del self.sgh
        self.tempdir.cleanup()
        del self.client
        self.server.finalize()
        del self.server

    def test_len(self):
        self.assertEqual(len(self.sgh), 1)
        self.assertEqual(self.sgh.size, 1)

    def test_getitem(self):
        self.assertIsInstance(self.sgh[0], mbc.ServiceHandle)
        with self.assertRaises(mbc.ClientException):
            self.sgh[1]

    def test_config(self):
        config = self.sgh.config
        self.assertIsInstance(config, dict)
        self.assertEqual(len(config.keys()), 1)
        self_address = str(self.server.margo.engine.address)
        self.assertIn(self_address, config)
        for k in ["margo", "providers", "bedrock"]:
            self.assertIn(k, config[self_address])

    def test_spec(self):
        s = self.sgh.spec
        self.assertIsInstance(s, dict)
        self.assertEqual(len(s.keys()), 1)
        self_address = str(self.server.margo.engine.address)
        self.assertIn(self_address, s)
        self.assertIsInstance(s[self_address], spec.ProcSpec)

    def test_query(self):
        script = "return $__config__.margo.argobots;"
        result = self.sgh.query(script)
        self.assertIsInstance(result, dict)
        self.assertEqual(len(result.keys()), 1)
        self_address = str(self.server.margo.engine.address)
        self.assertIn(self_address, result)
        # check that we can convert the result into an ArgobotsSpec
        s = spec.ArgobotsSpec.from_dict(result[self_address])



class TestProviderSelection(unittest.TestCase):

    def setUp(self):
        self.tempdir = tempfile.TemporaryDirectory()
        self.groupfile = os.path.join(self.tempdir.name, "group.flock")
        config = {
            "libraries": [
                "libflock-bedrock-module.so",
                "./libModuleA.so",
                "./libModuleB.so"
            ],
            "providers": [
                {
                    "name": "my_group",
                    "type": "flock",
                    "provider_id" : 1,
                    "config": {
                        "bootstrap": "self",
                        "file": self.groupfile,
                        "group": {"type": "static"}
                    }
                },
                {"name": "a1", "type": "module_a", "provider_id": 2, "tags": ["shard", "primary"]},
                {"name": "a2", "type": "module_a", "provider_id": 3, "tags": ["shard"]},
                {"name": "a3", "type": "module_a", "provider_id": 4, "tags": ["scratch"]},
                {"name": "b1", "type": "module_b", "provider_id": 5}
            ]
        }
        self.server = mbs.Server(address="na+sm", config=config)
        self.client = mbc.Client(self.server.margo.engine)
        self.sgh = self.client.make_service_group_handle_from_flock(self.groupfile)
        self.address = str(self.server.margo.engine.address)

    def tearDown(self):
        del self.sgh
        self.tempdir.cleanup()
        del self.client
        self.server.finalize()
        del self.server

    @staticmethod
    def names(coll):
        return {p.name for p in coll}

    def test_providers(self):
        providers = self.sgh.providers()
        self.assertEqual(len(providers), 5)
        a1 = next(p for p in providers if p.name == "a1")
        self.assertIsInstance(a1, mbc.ProviderInfo)
        self.assertEqual(a1.type, "module_a")
        self.assertEqual(a1.provider_id, 2)
        self.assertEqual(a1.address, self.address)
        self.assertEqual(a1.rank, 0)
        self.assertEqual(a1.tags, {"shard", "primary"})
        self.assertIn("a1", repr(a1))
        self.assertEqual(a1.expand("{name}-{rank}-{provider_id}"), "a1-0-2")

    def test_select(self):
        self.assertEqual(self.names(self.sgh.select()), {"my_group", "a1", "a2", "a3", "b1"})
        self.assertEqual(self.names(self.sgh.select(type="module_a")), {"a1", "a2", "a3"})
        self.assertEqual(self.names(self.sgh.select(type=["module_a", "module_b"])),
                         {"a1", "a2", "a3", "b1"})
        self.assertEqual(self.names(self.sgh.select(name="a2")), {"a2"})
        self.assertEqual(self.names(self.sgh.select(tags=["shard", "primary"])), {"a1"})
        self.assertEqual(self.names(self.sgh.select(tags="shard")), {"a1", "a2"})
        self.assertEqual(self.names(self.sgh.select(any_tags=["primary", "scratch"])), {"a1", "a3"})
        self.assertEqual(self.names(self.sgh.select(provider_id=5)), {"b1"})
        self.assertEqual(self.names(self.sgh.select(provider_id=[2, 5])), {"a1", "b1"})
        self.assertEqual(self.names(self.sgh.select(address=[self.address], tags=["shard"])),
                         {"a1", "a2"})
        self.assertEqual(len(self.sgh.select(address="na+sm://nowhere")), 0)
        self.assertEqual(self.names(self.sgh.select(lambda p: p.provider_id % 2 == 0)),
                         {"a1", "a3"})
        with self.assertRaises(TypeError):
            self.sgh.select(lambda p: True, type="module_a")

    def test_collection(self):
        coll = self.sgh.select(type="module_a")
        self.assertIsInstance(coll, mbc.ProviderCollection)
        self.assertEqual(len(coll), 3)
        self.assertEqual(coll[-1].name, coll[2].name)
        with self.assertRaises(IndexError):
            coll[3]
        keep = coll - self.sgh.select(tags=["scratch"])
        self.assertEqual(self.names(keep), {"a1", "a2"})
        self.assertEqual(self.names(coll & self.sgh.select(tags="primary")), {"a1"})
        union = self.sgh.select(tags="shard") | self.sgh.select(type="module_b")
        self.assertEqual(self.names(union), {"a1", "a2", "b1"})
        self.assertEqual(len(coll | coll), 3)

    def test_snapshot_restore_template(self):
        pfs = os.path.join(self.tempdir.name, "pfs")
        local = os.path.join(self.tempdir.name, "local")
        coll = self.sgh.select(tags="shard")
        coll.snapshot(pfs + "/shard-{rank}-{provider_id}", config={"label": "{name}"})
        for name, pid in [("a1", 2), ("a2", 3)]:
            with open(os.path.join(pfs, f"shard-0-{pid}", "snapshot.json")) as f:
                content = json.load(f)
            self.assertEqual(content["name"], name)
            self.assertEqual(content["options"], {"label": name})
            self.assertFalse(content["remove_source"])
        coll.restore(pfs + "/shard-{rank}-{provider_id}",
                     config={"new_root": local + "/shard-{rank}-{provider_id}"})
        for name, pid in [("a1", 2), ("a2", 3)]:
            with open(os.path.join(local, f"shard-0-{pid}", "restored.json")) as f:
                content = json.load(f)
            self.assertEqual(content["name"], name)
            self.assertEqual(content["src_path"], os.path.join(pfs, f"shard-0-{pid}"))

    def test_snapshot_restore_callable(self):
        pfs = os.path.join(self.tempdir.name, "pfs")
        coll = self.sgh.select(tags="shard")
        path = lambda p: f"{pfs}/shard-{p.rank}-{p.provider_id}"
        coll.snapshot(path, remove_source=True)
        with open(os.path.join(pfs, "shard-0-2", "snapshot.json")) as f:
            self.assertTrue(json.load(f)["remove_source"])
        coll.restore(path)

    def test_snapshot_errors(self):
        pfs = os.path.join(self.tempdir.name, "pfs")
        # module_b and flock do not support snapshot
        with self.assertRaises(mbc.ClientException) as ctx:
            self.sgh.select().snapshot(pfs + "/{name}")
        self.assertIn("2 of 5", str(ctx.exception))
        self.assertIn('"b1"', str(ctx.exception))
        # the providers that support snapshot completed it
        self.assertTrue(os.path.exists(os.path.join(pfs, "a3", "snapshot.json")))
        # restore from a missing path
        with self.assertRaises(mbc.ClientException):
            self.sgh.select(name="a1").restore(pfs + "/missing")
        # an exception in the path callable propagates
        def bad_path(p):
            raise ValueError("bad path")
        with self.assertRaises(ValueError):
            self.sgh.select(name="a1").snapshot(bad_path)


if __name__ == '__main__':
    unittest.main()
