#!/usr/bin/env python3
"""
MMIO数据分析脚本
用于分析MMIO监控生成的CSV日志文件

使用方法:
    python3 mmio_analyzer.py <csv_file_path>

示例:
    python3 mmio_analyzer.py /fs/microsd/mmio_logs/mmio_log_20241021_173800.csv
"""

import pandas as pd
import matplotlib.pyplot as plt
import numpy as np
import sys
import os
from datetime import datetime
import argparse

class MMIOAnalyzer:
    def __init__(self, csv_file):
        self.csv_file = csv_file
        self.df = None
        self.load_data()

    def load_data(self):
        """加载CSV数据"""
        try:
            self.df = pd.read_csv(self.csv_file)
            print(f"✅ 成功加载数据: {len(self.df)} 条记录")

            # 转换时间戳为相对时间（秒）
            self.df['time_sec'] = (self.df['timestamp'] - self.df['timestamp'].min()) / 1000000

            # 转换地址为字符串格式
            self.df['address_str'] = self.df['address'].apply(lambda x: f"0x{x:08x}")

        except Exception as e:
            print(f"❌ 加载数据失败: {e}")
            sys.exit(1)

    def basic_stats(self):
        """基本统计信息"""
        print("\n" + "="*50)
        print("📊 基本统计信息")
        print("="*50)

        print(f"总记录数: {len(self.df):,}")
        print(f"时间范围: {self.df['timestamp'].min():,} - {self.df['timestamp'].max():,}")
        print(f"持续时间: {self.df['time_sec'].max():.2f} 秒")
        print(f"唯一地址数: {self.df['address'].nunique()}")
        print(f"访问类型分布:")
        print(f"  读取(R): {len(self.df[self.df['type'] == 'R']):,}")
        print(f"  写入(W): {len(self.df[self.df['type'] == 'W']):,}")

    def address_stats(self):
        """地址访问统计"""
        print("\n" + "="*50)
        print("🎯 地址访问统计 (Top 10)")
        print("="*50)

        addr_stats = self.df.groupby('address_str').agg({
            'timestamp': 'count',
            'value': ['min', 'max', 'mean'],
            'time_sec': ['min', 'max']
        }).round(2)

        addr_stats.columns = ['访问次数', '最小值', '最大值', '平均值', '首次访问', '最后访问']
        addr_stats = addr_stats.sort_values('访问次数', ascending=False)

        print(addr_stats.head(10))

        return addr_stats

    def frequency_analysis(self):
        """访问频率分析"""
        print("\n" + "="*50)
        print("⚡ 访问频率分析")
        print("="*50)

        # 计算每秒访问次数
        time_bins = np.arange(0, self.df['time_sec'].max() + 1, 1)
        freq_stats = []

        for i in range(len(time_bins) - 1):
            start_time = time_bins[i]
            end_time = time_bins[i + 1]
            count = len(self.df[(self.df['time_sec'] >= start_time) & (self.df['time_sec'] < end_time)])
            freq_stats.append(count)

        freq_stats = np.array(freq_stats)

        print(f"平均每秒访问次数: {freq_stats.mean():.2f}")
        print(f"最大每秒访问次数: {freq_stats.max()}")
        print(f"最小每秒访问次数: {freq_stats.min()}")
        print(f"访问频率标准差: {freq_stats.std():.2f}")

        return freq_stats

    def plot_access_frequency(self, addr_stats):
        """绘制访问频率图"""
        plt.figure(figsize=(12, 8))

        # 子图1: Top 10地址访问次数
        plt.subplot(2, 2, 1)
        top_addresses = addr_stats.head(10)
        top_addresses['访问次数'].plot(kind='bar')
        plt.title('Top 10 Most Accessed MMIO Addresses')
        plt.xlabel('Address')
        plt.ylabel('Access Count')
        plt.xticks(rotation=45)

        # 子图2: 访问类型分布
        plt.subplot(2, 2, 2)
        type_counts = self.df['type'].value_counts()
        plt.pie(type_counts.values, labels=type_counts.index, autopct='%1.1f%%')
        plt.title('Access Type Distribution')

        # 子图3: 时间序列
        plt.subplot(2, 2, 3)
        plt.scatter(self.df['time_sec'], self.df['address'], alpha=0.6, s=1)
        plt.title('MMIO Access Timeline')
        plt.xlabel('Time (seconds)')
        plt.ylabel('Address')

        # 子图4: 访问频率分布
        plt.subplot(2, 2, 4)
        freq_stats = self.frequency_analysis()
        plt.hist(freq_stats, bins=50, alpha=0.7)
        plt.title('Access Frequency Distribution')
        plt.xlabel('Accesses per Second')
        plt.ylabel('Frequency')

        plt.tight_layout()
        plt.show()

    def plot_time_series(self):
        """绘制时间序列图"""
        plt.figure(figsize=(15, 10))

        # 按地址分组绘制时间序列
        top_addresses = self.df['address'].value_counts().head(5)

        for i, (addr, count) in enumerate(top_addresses.items()):
            plt.subplot(len(top_addresses), 1, i + 1)
            addr_data = self.df[self.df['address'] == addr]
            plt.scatter(addr_data['time_sec'], addr_data['value'], alpha=0.6, s=2)
            plt.title(f'Address 0x{addr:08x} - {count} accesses')
            plt.xlabel('Time (seconds)')
            plt.ylabel('Value')

        plt.tight_layout()
        plt.show()

    def export_summary(self, addr_stats):
        """导出分析摘要"""
        summary_file = self.csv_file.replace('.csv', '_analysis_summary.txt')

        with open(summary_file, 'w', encoding='utf-8') as f:
            f.write("MMIO数据分析摘要\n")
            f.write("="*50 + "\n")
            f.write(f"分析文件: {self.csv_file}\n")
            f.write(f"分析时间: {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}\n")
            f.write(f"总记录数: {len(self.df):,}\n")
            f.write(f"持续时间: {self.df['time_sec'].max():.2f} 秒\n")
            f.write(f"唯一地址数: {self.df['address'].nunique()}\n")
            f.write("\nTop 10 地址访问统计:\n")
            f.write(addr_stats.head(10).to_string())
            f.write("\n\n访问类型分布:\n")
            f.write(self.df['type'].value_counts().to_string())

        print(f"\n📄 分析摘要已保存到: {summary_file}")

    def run_analysis(self):
        """运行完整分析"""
        print("🔍 开始MMIO数据分析...")

        # 基本统计
        self.basic_stats()

        # 地址统计
        addr_stats = self.address_stats()

        # 频率分析
        self.frequency_analysis()

        # 导出摘要
        self.export_summary(addr_stats)

        # 绘制图表
        try:
            self.plot_access_frequency(addr_stats)
            self.plot_time_series()
        except Exception as e:
            print(f"⚠️  绘图失败: {e}")
            print("提示: 如果在无图形界面环境中运行，请忽略此错误")

def main():
    parser = argparse.ArgumentParser(description='MMIO数据分析工具')
    parser.add_argument('csv_file', help='CSV日志文件路径')
    parser.add_argument('--no-plot', action='store_true', help='不显示图表')

    args = parser.parse_args()

    if not os.path.exists(args.csv_file):
        print(f"❌ 文件不存在: {args.csv_file}")
        sys.exit(1)

    analyzer = MMIOAnalyzer(args.csv_file)
    analyzer.run_analysis()

    print("\n✅ 分析完成!")

if __name__ == "__main__":
    main()
