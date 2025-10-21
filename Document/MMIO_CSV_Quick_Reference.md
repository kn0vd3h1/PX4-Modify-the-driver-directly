# MMIO CSV文件位置快速参考

## 📁 文件位置
```
/fs/microsd/mmio_logs/
```

## 📝 文件命名
```
mmio_log_YYYYMMDD_HHMMSS.csv
例如: mmio_log_20241021_185700.csv
```

## 🔍 常用命令

### 查看文件
```bash
# 查看所有日志文件
ls /fs/microsd/mmio_logs/

# 查看文件大小
ls -lh /fs/microsd/mmio_logs/

# 查看最新文件内容
cat /fs/microsd/mmio_logs/mmio_log_*.csv
```

### 复制到电脑
```bash
# 启动USB存储模式
usb_connected start

# 在电脑上访问SD卡，复制mmio_logs目录
# 完成后停止USB模式
usb_connected stop
```

## 📊 文件格式
```csv
timestamp,address,value,size,type
1234567890,0x40013c14,0x00000001,32,W
```

## ⚙️ 配置参数
- **路径**: `/fs/microsd/mmio_logs/`
- **最大文件**: 10MB
- **刷新间隔**: 5秒
- **文件权限**: 644

## 🚨 故障排除
- **文件创建失败**: 检查SD卡挂载
- **写入失败**: 检查存储空间
- **权限问题**: 检查目录权限
