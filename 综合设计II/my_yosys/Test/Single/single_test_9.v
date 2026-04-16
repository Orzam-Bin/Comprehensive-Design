// Test: 多变量声明（input a,b,c）

module single_test_multi_decl;

    input a, b, c;
    output y;

    assign y = (a & b) | c;

endmodule