# (C) 2018 The University of Chicago
# See COPYRIGHT in top-level directory.


"""
.. module:: client
   :synopsis: This package provides access to the Bedrock C++ wrapper

.. moduleauthor:: Matthieu Dorier <mdorier@anl.gov>


"""


import pybedrock_client
import pymargo.core
import pymargo
import json
from typing import Callable, Iterable
from .spec import ProcSpec, XstreamSpec, PoolSpec, ProviderSpec


from .exception import BedrockException
ClientException = BedrockException
ProviderInfo = pybedrock_client.ProviderInfo


def _to_json_str(config: str|dict) -> str:
    return config if isinstance(config, str) else json.dumps(config)


class ServiceHandle:

    def __init__(self, internal, client):
        self._internal = internal
        self._client = client

    @property
    def client(self):
        return self._client

    @property
    def address(self):
        return self._internal.address

    @property
    def provider_id(self):
        return self._internal.provider_id

    @property
    def config(self):
        return json.loads(self._internal.get_config())

    @property
    def spec(self):
        return ProcSpec.from_dict(self.config)

    def query(self, script: str):
        return json.loads(self._internal.query_config(script))

    def load_module(self, path: str):
        self._internal.load_module(path)

    def _ensure_config_str(self, config):
        if isinstance(config, str):
            return config
        elif isinstance(config, dict):
            return json.dumps(config)
        else:
            return config.to_json()

    def add_pool(self, config: str|dict|PoolSpec):
        config = self._ensure_config_str(config)
        self._internal.add_pool(config)

    def remove_pool(self, name: str):
        self._internal.remove_pool(name)

    def add_xstream(self, config: str|dict|XstreamSpec):
        config = self._ensure_config_str(config)
        self._internal.add_xstream(config)

    def remove_xstream(self, name: str):
        self._internal.remove_xstream(name)

    def add_provider(self, description: str|dict|ProviderSpec):
        description = self._ensure_config_str(description)
        return self._internal.add_provider(description)

    def snapshot_provider(self, provider: str, dest_path: str,
                          config: str|dict = "{}", remove_source: bool = False):
        self._internal.snapshot_provider(
            provider, dest_path, _to_json_str(config), remove_source)

    def restore_provider(self, provider: str, src_path: str,
                         config: str|dict = "{}"):
        self._internal.restore_provider(provider, src_path, _to_json_str(config))


PathArg = str | Callable[[ProviderInfo], str]


class ProviderCollection:
    """
    Ordered set of providers that ServiceGroupHandle.select() returns.

    The collection supports len(), indexing, iteration, and the set
    operators | (union), & (intersection) and - (difference).

    The path arguments of snapshot() and restore() are a template string
    or a callable that receives a ProviderInfo. The template tokens are
    {name}, {type}, {provider_id}, {address} and {rank}. The same tokens
    are expanded in the string values of the config.

    The batch operations run all the RPCs concurrently in C++ and return
    when all of them completed. If one or more RPCs fail, they raise one
    ClientException that lists all the failures.
    """

    def __init__(self, internal):
        self._internal = internal

    def __len__(self):
        return len(self._internal)

    def __getitem__(self, index: int) -> ProviderInfo:
        n = len(self._internal)
        if index < 0:
            index += n
        if index < 0 or index >= n:
            raise IndexError("ProviderCollection index out of range")
        return self._internal[index]

    def __iter__(self):
        return iter(self._internal)

    def __repr__(self):
        return f"ProviderCollection({list(self)})"

    def __or__(self, other: "ProviderCollection"):
        return ProviderCollection(self._internal | other._internal)

    def __and__(self, other: "ProviderCollection"):
        return ProviderCollection(self._internal & other._internal)

    def __sub__(self, other: "ProviderCollection"):
        return ProviderCollection(self._internal - other._internal)

    def snapshot(self, dest: PathArg, config: str|dict = "{}",
                 remove_source: bool = False):
        self._internal.snapshot(dest, _to_json_str(config), remove_source)

    def restore(self, src: PathArg, config: str|dict = "{}"):
        self._internal.restore(src, _to_json_str(config))


def _as_list(value) -> list:
    if isinstance(value, (str, int)):
        return [value]
    return list(value)


class ServiceGroupHandle:

    def __init__(self, internal, client):
        self._internal = internal
        self._client = client

    @property
    def client(self):
        return self._client

    def refresh(self):
        self._internal.refresh()

    @property
    def size(self):
        return self._internal.size

    def __len__(self):
        return self.size

    def __getitem__(self, index: int):
        return ServiceHandle(self._internal[index], self.client)

    @property
    def config(self):
        return json.loads(self._internal.get_config())

    @property
    def spec(self):
        config = self.config
        spec = {}
        for k, v in config.items():
            spec[k] = ProcSpec.from_dict(v)
        return spec

    def query(self, script: str):
        return json.loads(self._internal.query_config(script))

    def providers(self) -> list[ProviderInfo]:
        return self._internal.providers()

    def select(self, predicate: Callable[[ProviderInfo], bool]|None = None, *,
               name: str|Iterable[str]|None = None,
               type: str|Iterable[str]|None = None,
               provider_id: int|Iterable[int]|None = None,
               address: str|Iterable[str]|None = None,
               tags: str|Iterable[str]|None = None,
               any_tags: Iterable[str]|None = None) -> ProviderCollection:
        """
        Select providers in the group.

        Give a predicate, or keyword arguments, not both. The keyword
        arguments are combined with AND. The name, type, provider_id and
        address arguments accept one value or a list of values; a provider
        matches if its value is in the list. A provider must have all the
        tags in tags, and at least one of the tags in any_tags.
        """
        filters = (name, type, provider_id, address, tags, any_tags)
        if predicate is not None:
            if any(f is not None for f in filters):
                raise TypeError("select() accepts a predicate or keyword arguments, not both")
            return ProviderCollection(self._internal.select(predicate))
        f = pybedrock_client.ProviderFilter()
        if name is not None:
            f.names(_as_list(name))
        if type is not None:
            f.types(_as_list(type))
        if provider_id is not None:
            f.provider_ids(_as_list(provider_id))
        if address is not None:
            f.addresses([str(a) for a in _as_list(address)])
        if tags is not None:
            for t in _as_list(tags):
                f.tag(t)
        if any_tags is not None:
            f.any_tag(_as_list(any_tags))
        return ProviderCollection(self._internal.select(f))


class Client:

    def __init__(self, arg):
        if isinstance(arg, pymargo.core.Engine):
            self._engine = arg
            self._owns_engine = False
        elif isinstance(arg, str):
            self._engine = pymargo.core.Engine(arg, pymargo.client)
            self._owns_engine = True
        else:
            raise TypeError(f'Invalid argument type {type(arg)}')
        self._internal = pybedrock_client.Client(self._engine.get_internal_mid())

    def __del__(self):
        if self._owns_engine:
            self._engine.finalize()
            del self._engine

    @property
    def mid(self):
        return self._internal.margo_instance_id

    @property
    def engine(self):
        return self._engine

    def make_service_handle(self, address: str|pymargo.core.Address, provider_id: int = 0):
        if isinstance(address, pymargo.core.Address):
            address = str(address)
        return ServiceHandle(
            self._internal.make_service_handle(address=address, provider_id=provider_id),
            self)

    def make_service_group_handle(self, addresses: list[str], provider_id: int = 0):
        return ServiceGroupHandle(
            self._internal.make_service_group_handle(addresses, provider_id),
            self)

    def make_service_group_handle_from_flock(self, groupfile: str, provider_id: int = 0):
        return ServiceGroupHandle(
                self._internal.make_service_group_handle_from_flock_file(groupfile, provider_id),
                self)
