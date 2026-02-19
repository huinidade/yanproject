# yanproject

## Dashboard 项目 (Dashboard Project)

这是一个现代化的仪表板应用程序，用于实时监控数据和系统状态。

### 功能特点 (Features)

- 📊 **实时数据统计**: 显示用户数量、访问量、收入等关键指标
- 📈 **数据可视化**: 交互式图表展示访问趋势
- 🔔 **活动监控**: 实时显示系统活动和事件
- 📱 **响应式设计**: 完美适配桌面和移动设备
- ⚡ **动画效果**: 流畅的数字动画和图表动画

### 如何使用 (How to Use)

1. 打开 `dashboard/index.html` 文件在浏览器中查看
2. 或者使用本地服务器运行:

```bash
cd dashboard
python3 -m http.server 8000
# 然后在浏览器中访问 http://localhost:8000
```

### 项目结构 (Project Structure)

```
yanproject/
├── dashboard/
│   ├── index.html    # 主页面
│   ├── styles.css    # 样式文件
│   └── script.js     # 交互脚本
└── README.md         # 项目说明
```

### 技术栈 (Tech Stack)

- HTML5
- CSS3 (包含 Grid 布局和动画)
- JavaScript (原生 ES6+)
- Canvas API (用于图表绘制)

### 预览 (Preview)

仪表板包含以下部分:
- 4个统计卡片: 总用户数、今日访问、总收入、系统状态
- 1个访问趋势图表: 显示12个月的访问数据
- 1个最近活动列表: 实时显示系统活动

---

© 2026 Dashboard Project | Made with ❤️