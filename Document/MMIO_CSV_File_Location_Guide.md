# MMIO CSV日志文件保存位置说明

## 📁 文件保存位置

### 主要存储路径
```
/fs/microsd/mmio_logs/
```

### 完整路径说明
- **设备路径**: `/fs/microsd/mmio_logs/`
- **挂载点**: SD卡根目录下的`mmio_logs`文件夹
- **访问方式**: 通过PX4的SD卡文件系统访问

## 📋 文件命名规则

### 命名格式
```
mmio_log_YYYYMMDD_HHMMSS.csv
```

### 命名示例
```
mmio_log_20241021_185700.csv  # 2024年10月21日 18:57:00创建
mmio_log_20241021_190200.csv  # 2024年10月21日 19:02:00创建
mmio_log_20241022_083000.csv  # 2024年10月22日 08:30:00创建
```

### 时间格式说明
- **YYYY**: 4位年份
- **MM**: 2位月份 (01-12)
- **DD**: 2位日期 (01-31)
- **HH**: 2位小时 (00-23)
- **MM**: 2位分钟 (00-59)
- **SS**: 2位秒数 (00-59)

## 🔧 文件管理机制

### 自动创建
- 系统启动时自动创建`mmio_logs`目录
- 每次启动MMIO监控时创建新的CSV文件
- 文件名基于当前系统时间

### 文件轮转
- **大小限制**: 10MB (可配置)
- **轮转机制**: 文件超过限制时自动创建新文件
- **保留策略**: 旧文件保留，不自动删除

### 配置参数
```c
#define MMIO_FILE_PATH "/fs/microsd/mmio_logs/"  // 文件路径
#define MMIO_MAX_FILE_SIZE_MB 10                 // 最大文件大小
```

## 📊 文件内容格式

### CSV文件结构
```csv
timestamp,address,value,size,type
1234567890,0x40013c14,0x00000001,32,W
1234567891,0x4001300c,0x12345678,32,R
1234567892,0x40026408,0x00000000,32,W
```

### 字段说明
| 字段 | 类型 | 说明 | 示例 |
|------|------|------|------|
| timestamp | uint64 | 时间戳(微秒) | 1234567890 |
| address | hex | MMIO地址(十六进制) | 0x40013c14 |
| value | hex | 访问的值(十六进制) | 0x00000001 |
| size | int | 访问大小(位) | 32 |
| type | char | 访问类型 | W(写)/R(读) |

## 🔍 查看和访问文件

### 在NSH中查看
```bash
# 查看日志目录
ls /fs/microsd/mmio_logs/

# 查看文件详细信息
ls -la /fs/microsd/mmio_logs/

# 查看文件大小
ls -lh /fs/microsd/mmio_logs/

# 查看最新文件内容
cat /fs/microsd/mmio_logs/mmio_log_*.csv

# 查看文件头部
head -10 /fs/microsd/mmio_logs/mmio_log_20241021_185700.csv

# 查看文件尾部
tail -10 /fs/microsd/mmio_logs/mmio_log_20241021_185700.csv
```

### 文件状态检查
```bash
# 检查SD卡挂载状态
df -h

# 检查目录权限
ls -la /fs/microsd/

# 检查文件系统
fsck /dev/mmcblk0p1
```

## 💾 文件复制到电脑

### 方法一：USB Mass Storage模式
```bash
# 1. 启动USB存储模式
usb_connected start

# 2. 在电脑上访问SD卡
# Windows: 可移动磁盘
# Linux: /media/目录

# 3. 复制文件
# 直接复制 /fs/microsd/mmio_logs/ 目录

# 4. 停止USB存储模式
usb_connected stop
```

### 方法二：MAVLink FTP
```bash
# 使用QGroundControl的Files页面
# 或使用mavftp命令行工具
mavftp --mavlink-udp:127.0.0.1:14550 get /fs/microsd/mmio_logs/mmio_log_20241021_185700.csv ./mmio_log_20241021_185700.csv
```

### 方法三：串口传输
```bash
# 使用base64编码传输
base64 /fs/microsd/mmio_logs/mmio_log_20241021_185700.csv > /tmp/mmio_log.b64
# 然后通过串口工具复制内容到电脑
```

## 📈 文件使用和分析

### Python分析脚本
```python
import pandas as pd

# 读取CSV文件
df = pd.read_csv('/path/to/mmio_log_20241021_185700.csv')

# 基本统计
print(f"总记录数: {len(df)}")
print(f"唯一地址数: {df['address'].nunique()}")

# 按地址统计
addr_stats = df.groupby('address').size().sort_values(ascending=False)
print("地址访问统计:")
print(addr_stats.head(10))
```

### Excel分析
1. 直接打开CSV文件
2. 使用数据透视表分析
3. 创建图表可视化
4. 使用筛选功能查看特定地址

### 命令行分析
```bash
# 统计访问次数
cut -d',' -f2 mmio_log_*.csv | sort | uniq -c | sort -nr

# 查看特定地址的访问
grep "0x40013c14" mmio_log_*.csv

# 统计访问类型
cut -d',' -f5 mmio_log_*.csv | sort | uniq -c
```

## ⚠️ 注意事项

### 存储空间管理
- **文件大小**: 每小时约180MB
- **建议**: 定期清理旧文件
- **监控**: 注意SD卡剩余空间

### 文件权限
- **创建权限**: 644 (rw-r--r--)
- **目录权限**: 755 (rwxr-xr-x)
- **访问权限**: 所有用户可读

### 性能考虑
- **写入频率**: 每5秒刷新一次
- **I/O影响**: 对系统性能影响<1%
- **建议**: 使用高速SD卡

## 🔧 故障排除

### 常见问题

#### 1. 文件创建失败
```
[mmio_monitor] Failed to create log file: /fs/microsd/mmio_logs/mmio_log_20241021_185700.csv (errno=2)
```
**解决方案**: 检查SD卡是否正确挂载

#### 2. 写入失败
```
[mmio_monitor] Failed to write header (errno=28)
```
**解决方案**: 检查存储空间是否充足

#### 3. 权限问题
```
Permission denied
```
**解决方案**: 检查目录权限设置

### 调试命令
```bash
# 检查SD卡状态
df -h /fs/microsd/

# 检查目录权限
ls -la /fs/microsd/mmio_logs/

# 手动创建测试文件
touch /fs/microsd/mmio_logs/test.txt
echo "test" > /fs/microsd/mmio_logs/test.txt
```

## 📋 最佳实践

### 文件管理
1. **定期备份**: 重要数据及时复制到电脑
2. **空间监控**: 定期检查SD卡剩余空间
3. **文件清理**: 删除不需要的旧日志文件
4. **命名规范**: 保持文件命名的一致性

### 数据分析
1. **及时分析**: 定期分析日志文件
2. **工具使用**: 使用Python脚本进行批量分析
3. **数据可视化**: 创建图表便于理解
4. **异常检测**: 关注异常访问模式

### 系统维护
1. **监控状态**: 定期检查MMIO监控状态
2. **性能监控**: 关注系统性能影响
3. **日志轮转**: 确保文件轮转正常工作
4. **故障处理**: 及时处理文件系统问题

## 📄 相关文档

- **`MMIO_File_Logging_Usage_Guide.md`** - 详细使用说明
- **`MMIO_File_Logging_Simple_Implementation.md`** - 技术实现细节
- **`mmio_analyzer.py`** - Python数据分析脚本

## 🎯 总结

MMIO CSV日志文件保存在`/fs/microsd/mmio_logs/`目录下，采用时间戳命名，支持自动轮转和管理。通过USB Mass Storage模式可以方便地将文件复制到电脑进行分析，为MMIO监控数据的存储和分析提供了完整的解决方案。
