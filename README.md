# 缠论线段自动划分

给 Windows 版通达信使用的主图指标。它从当前周期的行情里识别笔的顶底，再按特征序列和线段破坏规则确认线段。装好以后，在通达信里打开一只股票或指数的 K 线图，调出指标即可复盘。

[![下载 32 位通达信版](docs/assets/download-32.svg)](https://github.com/foranarchocommunism-crypto/tdx-segment/releases/download/v1.0.0/TDXSegment-v1.0.0-windows-x86.zip)　[![下载 64 位通达信版](docs/assets/download-64.svg)](https://github.com/foranarchocommunism-crypto/tdx-segment/releases/download/v1.0.0/TDXSegment-v1.0.0-windows-x64.zip)

[图文安装](docs/user/usage.md)　·　[笔与线段的划分规则](docs/algorithm/guide.md)　·　[v1.0.0 发布页](https://github.com/foranarchocommunism-crypto/tdx-segment/releases/tag/v1.0.0)

## 中信证券 5 分钟图

以下两张图截自通达信 V7.71 的同一历史窗口，从 9 月 16 日开始。图中沿笔的顶底画白色细线，确认线段后用黄色粗线连接段首和段尾。

### 主图叠加 · 02 公式

在完整的 K 线图上叠加笔和线段。沿着一条线段往回看，可以找到对应的笔和原始 K 线。

![中信证券 5 分钟主图叠加，从 9 月 16 日起显示原始 K 线及多条线段](docs/assets/5min-overlay.jpg)

### 主图替换 · 03 公式

从上图切到主图替换，历史部分只画笔和线段。保留右侧最后一个已确认线段端点之后的 K 线，便于观察正在发展的走势。

![同一窗口的主图替换效果，保留白笔和黄色线段，右侧仍有 K 线](docs/assets/5min-replace.jpg)

下载时按**通达信主程序的位数**选包。解压后打开 `使用说明.html`，照图绑定插件并添加所需的公式。安装 03 时在公式编辑器里把画线方法选为「主图替换」。

[Sixun Huang](https://github.com/foranarchocommunism-crypto)　·　[MIT 许可证](LICENSE)
