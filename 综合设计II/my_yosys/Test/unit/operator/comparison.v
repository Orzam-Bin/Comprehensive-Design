// Comparison operators test
// Tests: ==, !=, <, >, <=, >=
module cmp_ops(a, b, y_eq, y_ne, y_lt, y_gt, y_le, y_ge);
    input [7:0] a;
    input [7:0] b;
    output y_eq;
    output y_ne;
    output y_lt;
    output y_gt;
    output y_le;
    output y_ge;

    assign y_eq = (a == b);
    assign y_ne = (a != b);
    assign y_lt = (a < b);
    assign y_gt = (a > b);
    assign y_le = (a <= b);
    assign y_ge = (a >= b);
endmodule
