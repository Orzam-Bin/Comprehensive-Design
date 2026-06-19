// Constant folding and propagation test
// Tests: optimizer should evaluate constant expressions
module opt_const_fold(a, b,
                      y_and0, y_and1, y_or0, y_or1,
                      y_xor0, y_xor1, y_add0, y_mul0, y_mul1);
    input [3:0] a;
    input [3:0] b;
    output [3:0] y_and0;
    output [3:0] y_and1;
    output [3:0] y_or0;
    output [3:0] y_or1;
    output [3:0] y_xor0;
    output [3:0] y_xor1;
    output [3:0] y_add0;
    output [3:0] y_mul0;
    output [3:0] y_mul1;

    // AND with 0 -> should fold to 0
    assign y_and0 = a & 4'd0;
    // AND with all 1s -> should fold to a
    assign y_and1 = a & 4'hF;
    // OR with 0 -> should fold to a
    assign y_or0 = a | 4'd0;
    // OR with all 1s -> should fold to all 1s
    assign y_or1 = a | 4'hF;
    // XOR with 0 -> should fold to a
    assign y_xor0 = a ^ 4'd0;
    // XOR with self -> should fold to 0
    assign y_xor1 = a ^ a;
    // ADD with 0 -> should fold to a
    assign y_add0 = a + 4'd0;
    // MUL with 0 -> should fold to 0
    assign y_mul0 = a * 4'd0;
    // MUL with 1 -> should fold to a
    assign y_mul1 = a * 4'd1;
endmodule
