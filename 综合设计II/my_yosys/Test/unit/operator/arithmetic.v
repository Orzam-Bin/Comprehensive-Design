// Arithmetic operations test
// Tests: +, -, *, /
module arith_ops(a, b, y_add, y_sub, y_mul, y_div);
    input [7:0] a;
    input [7:0] b;
    output [7:0] y_add;
    output [7:0] y_sub;
    output [7:0] y_mul;
    output [7:0] y_div;

    assign y_add = a + b;
    assign y_sub = a - b;
    assign y_mul = a * b;
    assign y_div = a / b;
endmodule
