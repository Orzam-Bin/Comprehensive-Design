// Gate-level operations test (adapted from Yosys wreduce concept)
// Tests: &, |, ^, ~, unary negation
module gate_ops(a, b, y_and, y_or, y_xor, y_nand, y_nor, y_xnor, y_not_a, y_not_b, y_neg);
    input [3:0] a;
    input [3:0] b;
    output [3:0] y_and;
    output [3:0] y_or;
    output [3:0] y_xor;
    output [3:0] y_nand;
    output [3:0] y_nor;
    output [3:0] y_xnor;
    output [3:0] y_not_a;
    output [3:0] y_not_b;
    output [3:0] y_neg;

    assign y_and = a & b;
    assign y_or  = a | b;
    assign y_xor = a ^ b;
    assign y_nand = ~(a & b);
    assign y_nor  = ~(a | b);
    assign y_xnor = ~(a ^ b);
    assign y_not_a = ~a;
    assign y_not_b = ~b;
    assign y_neg = -a;
endmodule
