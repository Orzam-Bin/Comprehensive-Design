// Shift operations test (verifies Bug 2 fix)
// Tests: <<, >>
module shift_ops(a, b, y_shl, y_shr);
    input [7:0] a;
    input [2:0] b;
    output [7:0] y_shl;
    output [7:0] y_shr;

    assign y_shl = a << b;
    assign y_shr = a >> b;
endmodule
