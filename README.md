# 电子科技大学 工业软件 综合设计

#### 小组成员：张聚彬 胡丙炳 周勤添 邵裕航

### 综合设计I  电路原理图编辑器的设计与实现

### 综合设计II 逻辑综合工具的设计与实现

#### 任务

- Verilog编译器的设计与实现
  - lexer
    - 输入：string (Verilog代码)
    - 输出：vector <token>
    - 要求：支持 assign；&，|，！；标识符
  - parser
    - 输入：vector <token>
    - 输出：AST
    - 要求：解析assign语句，支持表达式树
  - ast-to-rtl
    - 输入：AST
    - 输出：RTLIL
    - 要求：支持多输入
  - compiler
    - 要求：集合前三个小模块，暴露接口
- 电路网表图的绘制（dot语言实现）
- 优化方法的设计和实现

