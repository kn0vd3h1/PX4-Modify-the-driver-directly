# MMIO日志解析脚本
# 用于分析MMIO访问日志，统计访问频率最高的地址

import csv                                    # CSV文件处理库
from collections import Counter               # 计数器库，用于统计频率

# 打开MMIO日志CSV文件
with open("mmio_log.csv") as f:
    reader = csv.DictReader(f)               # 创建CSV字典读取器
    # 从CSV文件中提取所有地址，将十六进制字符串转换为整数
    addrs = [int(row["addr"], 16) for row in reader]

# 使用Counter统计每个地址的访问次数
c = Counter(addrs)

# 输出访问频率最高的前10个地址
for addr, cnt in c.most_common(10):
    print(f"0x{addr:08X}: {cnt} accesses")   # 格式化输出地址和访问次数
