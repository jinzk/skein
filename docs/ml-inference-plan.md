# ML 推理能力状态

状态：**推理数学与轻量层原型完成**。训练、CUDA、模型运行时属于后续独立阶段。

## 目标

当前阶段只覆盖 **inference-first** 所需的基础能力：

- tensor / linalg 数学原语
- 轻量推理层
- 可选 CPU 高性能后端
- 采样与 loss 辅助函数

不在本阶段承诺：

- autograd / 训练循环
- optimizer / 分布式训练
- CUDA / device / stream 抽象
- ONNX Runtime / llama.cpp 集成
- 模型格式与加载
- 完整 Transformer / LLM runtime

## 已完成

### 数学与解码

这些数学与层位于 `std.nn`（原 `std.linalg` 的 ML 部分已迁出）：

- `softmax` / `log_softmax` / `temperature_softmax`
- `argmax` / `argmin` / `top_k`
- `sample` / `sample_top_k` / `sample_top_p` / `gumbel_softmax`
- `cross_entropy` / `mse_loss` / `binary_cross_entropy`

### 层与推理组合

- `linear` / `Linear`
- `layer_norm` / `rms_norm` / `LayerNorm`
- `embedding_lookup` / `Embedding`
- `attention` / `multi_head_attention` / `MultiHeadAttention`
- causal mask / custom mask
- `relu`
- `Mlp`

### 线性代数后端

- `std.linalg` 基于 `std.tensor`
- OpenBLAS/LAPACK 可选 tensor plugin
- `matmul` / `solve` / `inverse` / `det` backend override
- QR / SVD / Eigh / eig / eigvals / Cholesky / lstsq
- 复数 `solve` / `inverse` / `det` / `eig` / `eigvals`（可选插件，re/im 打包为交错复数 buffer）
- f32 / f64 支持（由对应 op 决定）
- dtype-aware backend 选择

## 边界

- 训练交给 PyTorch/Python；Skein 当前专注推理和服务集成。
- OpenBLAS 是可选插件，不进入主程序默认依赖。
- CUDA 是后续可选后端，不是当前 ML 语义前提。
- 轻量层 struct 只做 forward，不包含参数初始化、反向传播或训练状态。

## 后续阶段

1. 推理运行时接口（ONNX Runtime / llama.cpp 等可选插件）
2. device / stream / allocator 抽象
3. CUDA / cuBLAS / cuDNN 可选后端
4. 如果需要训练：autograd / optimizer 独立项目
5. 模型格式、量化、批处理和 benchmark

## 验证

- Windows UCRT64 全量 ctest
- WSL Linux 全量 ctest
- OpenBLAS 插件测试
- docs sync / boundary check
