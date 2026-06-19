# My Yosys 项目规则

> 本文件会在每次 AI 编码对话中自动加载，确保 AI 遵循项目约定。

---

## 技术栈

| 类别       | 技术                                |
| ---------- | ----------------------------------- |
| 语言       | C++ (C++17 标准)                    |
| 构建系统   | MSBuild / Visual Studio 2022 (v143) |
| 编译器     | MSVC v143                           |
| 平台       | x64 Windows (Debug/Release)         |
| 外部依赖   | 无（纯标准库）                      |
| 可视化     | Graphviz (通过 dot 命令)            |
| 原生 Yosys | 通过 `system()` 调用比对            |

---

## 项目架构（分层设计）

```
应用层 (main.cpp)              交互式 Shell / 命令行 / 批处理
    ↓
前端 (Verilog Compiler)        Lexer → Parser → AST
    ↓
转换层 (AST → RTLIL)           表达式展开, Cell 生成, 运算符映射
    ↓
中间表示层 (Common/RTLIL)      Module / Wire / Cell / Design
    ↓
优化层 (Yosys Optimization)    Pass 架构: CSE / 常量传播 / 死代码消除等
    ↓
后端输出 (Netlist Plotter)     DOT 网表图 / PNG 渲染
```

---

## 目录结构

```
综合设计II/
├── my_yosys.sln
├── my_yosys/
│   ├── main.cpp                        # 程序入口
│   ├── Common/
│   │   ├── token.h                     # Token 枚举/结构体
│   │   ├── ast.h                       # AST 节点定义
│   │   ├── rtlil.h                     # RTLIL 中间表示
│   │   └── common.h                    # 聚合头文件
│   ├── Verilog Compiler/
│   │   ├── lexer.h / lexer.cpp         # 词法分析器
│   │   ├── parser.h / parser.cpp       # 递归下降语法分析器
│   │   ├── compiler.h / compiler.cpp   # 编译器入口
│   │   ├── ast-to-rtl.h / ast-to-rtl.cpp
│   │   └── ast-to-dot.h / ast-to-dot.cpp
│   ├── Netlist Plotter/
│   │   └── net.h / net.cpp
│   ├── Yosys Optimization/
│   │   └── opt.h / opt.cpp
│   └── Test/
│       ├── unit/                       # 单元测试 (operator/expression/syntax)
│       ├── optimize/                   # 优化器专项测试
│       ├── circuit/                    # 完整电路测试
│       └── script/                     # 批处理脚本 (run_all.sh/run_all.txt)
```

---

## 代码规范

### 命名约定

| 元素      | 风格                   | 示例                                    |
| --------- | ---------------------- | --------------------------------------- |
| 类名      | PascalCase             | `Lexer`, `NetlistOptimizer`             |
| 函数/方法 | camelCase              | `skipWhitespace()`, `parseIdentifier()` |
| 成员变量  | snake_case_ (尾下划线) | `input_`, `pos_`, `len_`                |
| 枚举值    | UPPER_CASE             | `TOKEN_MODULE`, `TOKEN_ASSIGN`          |
| 命名空间  | PascalCase             | `RTLIL`                                 |

### 编码风格

- **缩进**: 4 空格，禁用 Tab
- **行尾**: CRLF (Windows)
- **编码**: UTF-8 with BOM
- **C++ 标准**: C++17 (`/std:c++17`)
- **内存管理**: RAII + `std::unique_ptr`（禁止拷贝，允许移动）
- **错误处理**: 使用 `std::runtime_error`，附带位置信息
- **注释语言**: 中文
- **零外部依赖**: 只使用 C++ 标准库，不引入第三方库

### 头文件引用

由于项目目录包含空格（如 `Verilog Compiler`），`#include` 使用引号路径：

```cpp
#include "../Common/common.h"
#include "../Verilog Compiler/compiler.h"
```

---

## 构建与运行

### 构建

```powershell
# VS 命令行构建
msbuild my_yosys.sln /p:Configuration=Debug /p:Platform=x64

# 或直接在 Visual Studio 2022 中打开 my_yosys.sln → F7
```

### 运行

```powershell
# 交互模式
my_yosys.exe

# 单文件模式
my_yosys.exe <verilog_file.v> mine

# 批处理模式（进入交互 Shell 后）
run Test\Batch\batch_test.txt mine
```

### 可执行文件位置

```
my_yosys\x64\Debug\my_yosys.exe
```

---

## 关键类与职责

| 文件         | 类                                 | 职责                                |
| ------------ | ---------------------------------- | ----------------------------------- |
| `token.h`    | `Token`, `TokenType`               | 60+ Token 类型定义                  |
| `lexer.h`    | `Lexer`                            | 词法分析器，支持文件/字符串输入     |
| `parser.h`   | `Parser`                           | 递归下降语法分析，14 级运算符优先级 |
| `ast.h`      | `ASTNode`                          | 树形 AST，`unique_ptr` 管理子节点   |
| `rtlil.h`    | `Wire`, `Cell`, `Module`, `Design` | 中间表示数据结构                    |
| `compiler.h` | `Compiler`                         | 编译器入口，协调各阶段              |
| `opt.h`      | `NetlistOptimizer` 基类 + 7 个子类 | 可插拔 Pass 优化框架                |
| `net.h`      | `NetPlotter`                       | DOT 网表图导出                      |

---

## 已支持的 Verilog 语法

- `module ... endmodule`
- `input / output / reg / wire` 声明（含 `output reg`）
- `assign` 连续赋值
- 多位宽向量 `[msb:lsb]`
- 位选择 `a[3:0]` 和单比特选择 `a[0]`
- 位拼接 `{a, b}`
- 算术/位/逻辑/关系/比较/移位运算
- 三元运算符 `?:`
- `always @(posedge/negedge clk)` 和 `always @(*)` 块
- `if-else` 语句（时序和组合）
- `begin-end` 顺序块
- 阻塞赋值 `=` 和非阻塞赋值 `<=`
- 模块实例化（命名 `.port(sig)` 和位置连接）
- 多模块文件自动展平
- 多进制数字 (`4'b1010`, `8'hFF`)
- 单行/多行注释
- `read_il` 命令读取 ILang 格式文件

---

## 开发注意事项

1. **不引入第三方库** — 所有功能用 C++ 标准库实现
2. **Pass 设计模式** — 优化器继承 `NetlistOptimizer` 基类，通过 `NetlistOptimizerManager` 注册和调度
3. **AST 内存管理** — 使用 `std::unique_ptr`，禁止拷贝
4. **测试驱动** — 新增功能需在 `Test/Single/` 下添加 `.v` 测试用例
5. **与原版 Yosys 兼容** — 输出结果需能与原生 Yosys 比对验证
