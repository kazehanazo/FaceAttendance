# FaceAttendance 🎯

一个功能完整的**人脸识别考勤系统**，采用客户端-服务器架构，使用 C++ 和 Qt 框架开发，集成了先进的 AI 人脸识别技术。

![Language](https://img.shields.io/badge/Language-C%2B%2B-blue)
![Framework](https://img.shields.io/badge/Framework-Qt-green)
![Build](https://img.shields.io/badge/Build-CMake-orange)
![License](https://img.shields.io/badge/License-MIT-yellow)

---

## 📋 项目概述

FaceAttendance 是一个企业级人脸识别考勤解决方案，提供完整的人脸识别、验证、活体检测和数据管理功能。系统采用**分布式架构**，支持客户端本地推理和服务器集中管理，确保实时性和安全性。

### 🌟 核心特性

✅ **完整的人脸识别流程**
- 实时人脸检测 → 人脸对齐 → 特征提取 → 特征匹配

✅ **安全性防护**
- 活体检测（防御人脸照片/视频攻击）
- JWT 认证机制
- 加密通信支持

✅ **分布式架构**
- 客户端本地 AI 推理
- 服务器集中数据管理
- 支持多客户端并发连接

✅ **完整的数据管理**
- 员工信息管理
- 考勤记录存储
- 数据库连接池优化

✅ **实时通信**
- WebSocket 实时消息推送
- RESTful HTTP API 接口
- 双向数据同步

✅ **生产级代码质量**
- 线程池并发处理
- 完整的日志系统
- 健全的错误处理

---

## 🏗️ 项目架构

### 整体架构图

```
┌─────────────────────────────────────┐
│   FaceAttendanceClient (Qt)          │
│  - 摄像头采集                        │
│  - 本地人脸识别                      │
│  - ONNX 本地推理                     │
│  - 考勤数据管理                      │
└────────────┬────────────────────────┘
             │ HTTP/WebSocket
             │
┌────────────▼────────────────────────┐
│   FaceAttendanceServer (Qt + C++)    │
│  - AI 集中分析                       │
│  - 员工信息管理                      │
│  - 数据库存储                        │
│  - JWT 认证                          │
│  - 日志系统                          │
└─────────────────────────────────────┘
```

---

## 📂 项目结构

### 1️⃣ 客户端模块 (`FaceAttendanceClient/`)

**核心类说明：**

| 模块 | 文件 | 功能说明 |
|------|------|---------|
| **摄像头处理** | `CameraWorker.h/cpp` | 实时摄像头视频流采集和处理 |
| **人脸检测** | `FaceDetector.h/cpp` | 使用 ONNX 模型进行人脸检测 |
| **人脸对齐** | `FaceAligner.h/cpp` | 检测到的人脸进行几何对齐 |
| **特征提取** | `FaceEmbedding.h/cpp` | 提取人脸特征向量 |
| **活体检测** | `LivenessDetector.h/cpp` | 防止人脸照片/视频欺骗 |
| **本地推理** | `LocalAiWorker.h/cpp` | 使用 ONNX Runtime 进行本地推理 |
| **数据库** | `DatabaseManager.h/cpp` | 管理本地用户和考勤数据 |
| **网络通信** | `NetworkManager.h/cpp` | 与服务器交互，HTTP/WebSocket |
| **配置管理** | `ServerConfig.h/cpp` | 服务器地址、端口等配置 |
| **数据同步** | `SyncWorker.h/cpp` | 本地数据与服务器同步 |
| **图形界面** | `MainWindow.h/cpp/ui` | Qt 客户端主界面 |

**工作流程：**
```
摄像头采集 → 人脸检测 → 人脸对齐 → 特征提取 → 活体检测 → 特征匹配 → 考勤记录
                                                    ↓
                                          与服务器同步数据
```

### 2️⃣ 服务器模块 (`FaceAttendanceServer/`)

**核心类说明：**

| 模块 | 文件 | 功能说明 |
|------|------|---------|
| **AI 分析** | `AIAnalysisManager.h/cpp` | 集中处理人脸识别分析任务 |
| **HTTP 服务** | `HttpServer.h/cpp` | 提供 RESTful API 接口 |
| **WebSocket** | `WebSocketServer.h/cpp` | 实时双向通信 |
| **员工管理** | `EmployeeRegister.h/cpp` | 员工注册、信息管理 |
| **数据库** | `DatabaseManager.h/cpp` | SQL 数据库操作 |
| **连接池** | `SqlConnPool.h/cpp` | 数据库连接池管理 |
| **认证系统** | `JwtUtil.h/cpp` | JWT 令牌生成和验证 |
| **日志系统** | `Log.h/cpp` | 完整的日志记录机制 |
| **线程池** | `ThreadPool.h/cpp` | 高效并发任务处理 |
| **聊天 UI** | `ChatBubbleWidget.h/cpp` | Qt 聊天气泡组件 |
| **图形界面** | `MainWindow.h/cpp/ui` | 服务器管理后台 |

**核心流程：**
```
客户端请求 → HTTP/WebSocket → HttpServer → AI分析管理器 → 数据库
                                             ↓
                                        认证与授权(JWT)
                                             ↓
                                        多线程处理
                                             ↓
                                        日志记录
```

### 3️⃣ 第三方依赖 (`thirdParty/`)

| 库 | 用途 |
|----|------|
| **QXlsx** | Excel 文件读写（用于考勤数据导出） |
| **ONNX Runtime** | 深度学习模型推理引擎 |

---

## 🔧 技术栈

### 核心技术

| 技术 | 版本 | 用途 |
|------|------|------|
| **C++** | C++17 | 核心开发语言 |
| **Qt Framework** | 6.x | GUI 框架（客户端和服务器） |
| **CMake** | 3.16+ | 项目构建系统 |
| **ONNX Runtime** | Latest | AI 模型推理 |
| **OpenCV** | 4.x | 图像处理 |
| **SQLite/MySQL** | - | 数据库 |

### 关键库

- **人脸识别模型**：基于 ONNX 格式的深度学习模型
- **JWT 认证**：用于安全的身份验证
- **WebSocket**：实时通信协议
- **多线程**：并发任务处理

---

## 🚀 快速开始

### 系统要求

- **操作系统**：Linux / Windows / macOS
- **编译器**：GCC/Clang (C++17 支持) 或 MSVC
- **CMake**：3.16 或更高版本
- **Qt**：6.x LTS 版本
- **Python**：3.7+ (用于生成 ONNX 模型，可选)

### 编译步骤

#### 1. 克隆项目

```bash
git clone https://github.com/kazehanazo/FaceAttendance.git
cd FaceAttendance
```

#### 2. 安装依赖

**Ubuntu/Debian：**
```bash
sudo apt-get install qt6-base-dev qt6-tools-dev cmake libopencv-dev
```

**macOS (Homebrew)：**
```bash
brew install qt cmake opencv
```

**Windows：**
- 从 [Qt官网](https://www.qt.io/download) 下载 Qt 6.x
- 安装 CMake 和 Visual Studio

#### 3. 编译客户端

```bash
cd FaceAttendanceClient
mkdir build && cd build
cmake ..
cmake --build . --config Release
```

#### 4. 编译服务器

```bash
cd ../../FaceAttendanceServer
mkdir build && cd build
cmake ..
cmake --build . --config Release
```

### 运行应用

**启动服务器（先启动）：**
```bash
./FaceAttendanceServer/build/FaceAttendanceServer
```

**启动客户端：**
```bash
./FaceAttendanceClient/build/FaceAttendanceClient
```

---

## 📖 使用指南

### 客户端使用流程

1. **初始化配置**
   - 配置服务器地址和端口
   - 设置摄像头参数

2. **员工注册**
   - 输入员工信息
   - 采集人脸样本（多角度采集提高识别率）
   - 保存到本地和服务器

3. **人脸识别考勤**
   - 实时摄像头采集
   - 自动检测和识别人脸
   - 考勤数据同步到服务器
   - 查看考勤记录

### 服务器管理界面

- **员工管理**：查看、编辑、删除员工信息
- **考勤统计**：按日期、部门统计考勤数据
- **数据分析**：生成考勤报表
- **系统日志**：查看系统运行日志
- **权限管理**：管理用户和权限

---

## 🔐 安全特性

### 1. 人脸验证安全

- **活体检测**：检测是否为真实人脸（防止照片/视频欺骗）
- **多样本对比**：使用多个人脸样本提高识别准确率
- **置信度阈值**：只有高置信度的识别结果才被接受

### 2. 通信安全

- **JWT 认证**：每个请求都需要有效的 JWT 令牌
- **HTTPS/WSS**：支持加密通信
- **数据签名**：重要数据进行数字签名

### 3. 数据安全

- **本地加密**：敏感数据本地加密存储
- **数据库权限**：严格的数据库访问控制
- **审计日志**：所有关键操作都有日志记录

---

## 📊 数据库设计

### 主要数据表

**employees（员工表）**
```
- id: 员工 ID
- name: 姓名
- department: 部门
- face_embedding: 人脸特征向量
- register_time: 注册时间
- status: 状态（活跃/离职）
```

**attendance_records（考勤记录表）**
```
- id: 记录 ID
- employee_id: 员工 ID
- check_in_time: 签到时间
- check_out_time: 签出时间
- confidence: 识别置信度
- remarks: 备注
```

**users（用户表）**
```
- id: 用户 ID
- username: 用户名
- password_hash: 密码哈希值
- role: 用户角色（管理员/员工）
- created_at: 创建时间
```

---

## 🎯 应用场景

✅ **企业员工考勤**
- 自动化考勤记录
- 无需刷卡或指纹
- 实时考勤数据

✅ **智能安防**
- 访客识别和记录
- 异常人员告警
- 安全人脸库管理

✅ **会议签到**
- 会议自动签到
- 参会人员统计
- 会议记录关联

✅ **访客管理**
- 访客人脸注册
- 出入通道控制
- 访问记录追溯

---

## 🤝 贡献指南

我们欢迎社区贡献！请按照以下步骤：

1. **Fork** 本项目
2. 创建功能分支 (`git checkout -b feature/AmazingFeature`)
3. 提交更改 (`git commit -m 'Add some AmazingFeature'`)
4. 推送到分支 (`git push origin feature/AmazingFeature`)
5. 开启 Pull Request

### 贡献方向

- 🐛 报告和修复 Bug
- ✨ 添加新功能
- 📝 改进文档
- 🎨 优化 UI/UX
- 🚀 性能优化
- 🔐 安全加固

---

## 📝 许可证

本项目采用 **MIT 许可证**。详见 [LICENSE](LICENSE) 文件。

---

## 💬 联系方式

- **GitHub Issues**：[报告问题或提建议](https://github.com/kazehanazo/FaceAttendance/issues)
- **GitHub Discussions**：[讨论和交流](https://github.com/kazehanazo/FaceAttendance/discussions)
- **开发者**：[kazehanazo](https://github.com/kazehanazo)

---

## 🙏 致谢

感谢以下开源项目和社区的支持：

- [Qt Framework](https://www.qt.io/) - 跨平台 GUI 框架
- [ONNX Runtime](https://github.com/microsoft/onnxruntime) - AI 推理引擎
- [OpenCV](https://opencv.org/) - 计算机视觉库
- [QXlsx](https://github.com/QtExcel/QXlsx) - Excel 文件处理库

---

## 📚 相关资源

- [Qt 官方文档](https://doc.qt.io/)
- [ONNX 模型格式](https://onnx.ai/)
- [人脸识别基础知识](https://en.wikipedia.org/wiki/Facial_recognition_system)
- [JWT 认证标准](https://jwt.io/)

---

## 🗺️ 项目路线图

- [x] 基础人脸识别功能
- [x] 客户端-服务器架构
- [x] 活体检测模块
- [x] JWT 认证系统
- [ ] 支持 GPU 加速
- [ ] 分布式部署支持
- [ ] 移动端客户端
- [ ] 实时监控仪表板
- [ ] 集成更多 AI 模型

---

**最后更新**: 2026-08-23

**⭐ 如果项目对您有帮助，请给个 Star！**
