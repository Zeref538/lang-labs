"""Turn a raw recording into int32 pairs: (slot, bytes) for an allocation, (slot, -1) for a free."""
import array, gzip, struct, sys

raw, out = open(sys.argv[1], "rb").read(), array.array("i")
slot, spare, count = {}, [], 0
for freed, got, size in struct.iter_unpack("QQQ", raw):
    if got:                       # a realloc is recorded as: get the new block, then free the old one
        s = spare.pop() if spare else (count := count + 1) - 1
    old = slot.pop(freed, None) if freed else None
    if got:
        slot[got] = s
        out.extend((s, size))
    if old is not None:           # None = allocated before we were watching
        out.extend((old, -1))
        spare.append(old)
with gzip.GzipFile(sys.argv[2], "wb", mtime=0) as f:
    f.write(out.tobytes())
print(sys.argv[2], len(out) // 2, "calls")
