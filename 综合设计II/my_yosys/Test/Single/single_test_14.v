// CSE 测试：重复且可交换与不可交换的子表达式
module single_test_cse;
    wire a;
    wire b;
    wire y1;
    wire y2;
    wire y3;
    wire z1;
    wire z2;

    // 可合并（and 为交换律）
    assign y1 = a & b;
    assign y2 = a & b;
    assign y3 = y1 | y2;

    // 不可合并（sub 非交换律）
    assign z1 = a - b;
    assign z2 = a - b;
endmodule