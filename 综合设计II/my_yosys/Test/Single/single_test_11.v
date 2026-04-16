// Test: 一元运算符 ~ 和 ! 映射为 not 单元

module single_test_unary_ops;

    wire a;
    wire b;
    wire y;
    wire z;

    assign y = ~a;
    assign z = !b;

endmodule