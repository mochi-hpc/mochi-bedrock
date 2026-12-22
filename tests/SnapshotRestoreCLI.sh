#!/bin/bash
# Test bedrock-snapshot and bedrock-restore against a running bedrock daemon.
# Arguments: the directory that holds the bedrock executables.
# Run this script from the directory that holds the test modules.
set -u
BIN=$1
TMP=$(mktemp -d)
DAEMON_PID=

finish() {
    [ -n "$DAEMON_PID" ] && $BIN/bedrock-shutdown na+sm -f $TMP/group.flock > /dev/null 2>&1
    [ -n "$DAEMON_PID" ] && wait $DAEMON_PID
    rm -rf $TMP
}
trap finish EXIT

fail() { echo "FAILED: $1"; exit 1; }

cat > $TMP/config.json <<END
{
  "libraries": ["libflock-bedrock-module.so", "./libModuleA.so", "./libModuleB.so"],
  "providers": [
    {"name": "group", "type": "flock", "provider_id": 1,
     "config": {"bootstrap": "self", "file": "$TMP/group.flock", "group": {"type": "static"}}},
    {"name": "kv_0", "type": "module_a", "provider_id": 2, "tags": ["shard"]},
    {"name": "kv_1", "type": "module_a", "provider_id": 3, "tags": ["shard"]},
    {"name": "scratch", "type": "module_a", "provider_id": 4, "tags": ["scratch"]},
    {"name": "other", "type": "module_b", "provider_id": 5}
  ]
}
END

$BIN/bedrock na+sm -c $TMP/config.json > $TMP/daemon.log 2>&1 &
DAEMON_PID=$!
for i in $(seq 100); do [ -s $TMP/group.flock ] && break; sleep 0.1; done
[ -s $TMP/group.flock ] || fail "daemon did not start"

$BIN/bedrock-snapshot na+sm -f $TMP/group.flock --tag shard \
    --dest "$TMP/pfs/shard-{rank}-{provider_id}" --config '{"label": "{name}"}' \
    || fail "bedrock-snapshot"
grep -q '"label":"kv_0"' $TMP/pfs/shard-0-2/snapshot.json || fail "snapshot of kv_0"
grep -q '"label":"kv_1"' $TMP/pfs/shard-0-3/snapshot.json || fail "snapshot of kv_1"
[ -e $TMP/pfs/shard-0-4 ] && fail "scratch must not have a snapshot"

$BIN/bedrock-restore na+sm -f $TMP/group.flock --type module_a --any-tag shard \
    --src "$TMP/pfs/shard-{rank}-{provider_id}" \
    --config "{\"new_root\": \"$TMP/local/{name}\"}" \
    || fail "bedrock-restore"
[ -f $TMP/local/kv_0/restored.json ] || fail "restore of kv_0"
[ -f $TMP/local/kv_1/restored.json ] || fail "restore of kv_1"

# Errors must give a non-zero exit code
$BIN/bedrock-snapshot na+sm -f $TMP/group.flock --type module_b --dest "$TMP/pfs/{name}" \
    && fail "snapshot of a module_b provider must fail"
$BIN/bedrock-snapshot na+sm -f $TMP/group.flock --tag nothing --dest "$TMP/pfs/{name}" \
    && fail "an empty selection must fail"
$BIN/bedrock-restore na+sm -f $TMP/group.flock --provider-id 2 --src "$TMP/missing" \
    && fail "restore from a missing path must fail"

echo "PASSED"
exit 0
