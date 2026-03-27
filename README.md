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
    - 完善
      - 注释处理：实现忽略 // 与 /*  */ 两种注释的代码逻辑
      - 多字符操作符：完成多字符的解析，如逻辑与或 &&, ||，关系运算 ==, !=, <, >, <=, >=，移位运算 <<, >>
      - 关键符号与数组支持：位拼接符 {}，返回选择符 [] 以及冒号: ，取反运算符 ~ 和事件控制符@的解析处理
      - 关键字补充：如reg,always,initial,begin,end,if,else的解析
      - nextToken重构一下，用switch和case的组合，不要if-else if
  - parser
    - 输入：vector <token>
    - 输出：AST
    - 要求：解析assign语句，支持表达式树
    - 完善
      - 多变量声明：如input a,b,c
      - 位宽/向量声明：对[]d的处理，如 input [7:0] data 
      - 线网类型声明：如wire <name> reg <name>的声明
      - 运算符：^用作二元异或运算符，缺少+，-，*，==，<<
      - 内存泄漏：new了astnode后没有释放，用智能指针管理
  - ast-to-rtl
    - 输入：AST
    - 输出：RTLIL
    - 要求：支持多输入
    - 完善
      - 基础逻辑门：补充加减乘除，异或，比较运算等逻辑门
      - 支持多位宽：如assign y = a[3:0] & b[3:0]的处理
      - buildExpr中不支持操作符要用catch捕获，直接抛出std::runtime_error("Unsupported operator!");
  - compiler
    - 要求：集合前三个小模块，暴露接口，支持文件路径带有空格
- 电路网表图的绘制（dot语言实现）
- 优化方法的设计和实现

