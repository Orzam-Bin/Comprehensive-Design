# my_yosys 测试集

## 目录结构

```
Test/
├── unit/                    # 单元测试 (21个)
│   ├── operator/            #   运算符测试 (13个)
│   ├── expression/          #   表达式测试 (4个)
│   └── syntax/              #   语法测试 (2个)
├── optimize/                # 优化器测试 (8个)
├── circuit/                 # 完整电路测试 (5个)
├── script/                  # 批处理脚本 (1个)
└── README.md
```

## 测试清单 (32个 Verilog 文件)

### unit/operator/ — 运算符单元测试

| 文件 | 测试内容 | 来源 |
|------|---------|------|
| `arithmetic.v` | `+` `-` `*` `/` (8-bit) | 自建 |
| `bit_slice_concat.v` | 位选择 `a[7:4]` + 拼接 `{a,b}` | 原有(single_test_3) |
| `bitwise.v` | `&` `\|` `^` `~` `-` (一元) | 自建 |
| `comparison.v` | `==` `!=` `<` `>` `<=` `>=` (8-bit) | 自建 |
| `concat_bitselect.v` | `{}` + `[msb:lsb]` 混合 | 自建 |
| `eq_rel.v` | `==` `!=` `>` `<=` (1-bit) | 原有(single_test_12) |
| `logical.v` | `&&` `\|\|` `!` | 自建 |
| `mixed_ops.v` | `+` `-` `*` `/` `^` `>` 混合 | 原有(single_test_6) |
| `mul_div.v` | `*` `/` 专项 | 原有(single_test_13) |
| `shift.v` | `<<` `>>` (验证Bug 2修复) | 自建 |
| `ternary.v` | `?:` 嵌套/常量选择/同分支 (验证Bug 1修复) | 自建 |
| `unary_neg.v` | 一元取反 `-` / 一元正号 `+` | 原有 |
| `unary_not.v` | `~` `!` 一元运算 | 原有(single_test_11) |

### unit/expression/ — 表达式测试

| 文件 | 测试内容 | 来源 |
|------|---------|------|
| `basic_arith.v` | 多宽度算术: `(a+b)-8'b00001111` | 原有(single_test_1) |
| `chained_assign.v` | 链式组合赋值依赖 | 原有(single_test_2) |
| `precedence.v` | 运算符优先级 + 嵌套表达式 | 原有(single_test_4) |
| `dependency_graph.v` | 组合依赖图 | 原有(single_test_5) |

### unit/syntax/ — 语法测试

| 文件 | 测试内容 | 来源 |
|------|---------|------|
| `comments.v` | `//` 单行注释 + `/* */` 多行注释 | 原有(single_test_7) |
| `numbers.v` | 多进制常量 (b/h/d/o) | 原有(single_test_8) |

### optimize/ — 优化器测试

| 文件 | 测试内容 | 对应Pass |
|------|---------|---------|
| `algebraic.v` | `a&1` `a\|0` `a&~a` 等代数恒等式 | AlgebraicSimplification |
| `const_fold.v` | `a&0` `a\|4'hF` `a*0` 等常量折叠 | ConstantFolding |
| `cse.v` | 重复子表达式合并 | CommonSubexpressionElimination |
| `cse_reuse.v` | 可/不可复用子表达式区分 | CommonSubexpressionElimination |
| `dead_code_simple.v` | 简单死代码消除 | DeadCodeElimination |
| `dead_code_complex.v` | 部分死路径/未使用输出 | DeadCodeElimination |
| `mux_tree.v` | MUX树嵌套优化+常量选择器 | MuxTreeOptimization |
| `pattern_match.v` | `a & ~a => 0` 互补律模式匹配 | PatternMatching |

### circuit/ — 完整电路测试

| 文件 | 测试内容 | 来源 |
|------|---------|------|
| `half_adder.v` | 半加器 | shivamsingha/hardware-lab-verilog |
| `full_adder.v` | 全加器 | 同上(修复) |
| `ripple_adder_4bit.v` | 4位行波进位加法器 | 自建 |
| `combined.v` | 多运算符混合+位操作+比较+MUX | 自建 |
| `wreduce.v` | 加减乘除+移位+拼接+异或 (适配自Yosys) | Yosys tests/simple/wreduce.v |

## 运行测试

### 方式一: 命令行批处理 (推荐)

```bash
# 在项目根目录运行，自动遍历所有32个测试文件并汇总
bash Test/script/run_all.sh
```

输出示例:
```
[ 1/32] unit/operator             arithmetic.v    ... PASS
[20/32] optimize                  const_fold.v    ... PASS
[32/32] circuit                   wreduce.v       ... PASS
============================================
  结果: 32 通过 / 32 总计
```

### 方式二: 交互模式批处理

```
# 先启动交互终端
./x64/Debug/my_yosys.exe

# 在终端中输入
my_yosys> source Test/script/run_all.txt
```

> **注意:** 交互模式使用 `_getch()` 逐字符读取，不支持管道输入。批处理请用方式一。

### 方式三: 单文件测试

```bash
./x64/Debug/my_yosys.exe Test/circuit/half_adder.v mine
```

## 命名规范

- 文件名: `snake_case.v` — 描述测试内容 (`arithmetic.v`, `dead_code_simple.v`)
- 模块名: 保持原始模块名不变 (兼容已有设计)
- 分类原则:
  - `unit/` — 单一特性/边界测试
  - `optimize/` — 需要运行优化Pass后验证
  - `circuit/` — 完整的可综合电路设计
