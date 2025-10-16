import csv
from collections import Counter

with open("mmio_log.csv") as f:
    reader = csv.DictReader(f)
    addrs = [int(row["addr"], 16) for row in reader]

c = Counter(addrs)
for addr, cnt in c.most_common(10):
    print(f"0x{addr:08X}: {cnt} accesses")
