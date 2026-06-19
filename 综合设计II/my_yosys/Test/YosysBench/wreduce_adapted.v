// Adapted from Yosys tests/simple/wreduce.v
// Removed $signed system function calls, kept combinational assign logic
// Tests: unary minus, concatenation, XOR, addition, subtraction, shifts
module wreduce_adapted(a, b, x, y, z,
                       a32, b32, x32, y32, z32, w32);
    input [7:0] a;
    input [7:0] b;
    output [15:0] x;
    output [15:0] y;
    output [15:0] z;

    input [31:0] a32;
    input [31:0] b32;
    output [7:0] x32;
    output [7:0] y32;
    output [7:0] z32;
    output [7:0] w32;

    // Test 0: concatenation with unary minus and XOR (original concept, $signed removed)
    assign x = -{1'b0, a};
    assign y = {1'b0, a} + {1'b0, b};
    assign z = x ^ y;

    // Test 1: arithmetic, shift, and reduction (adapted)
    assign x32 = a32 - b32;
    assign y32 = a32 * b32;
    assign z32 = a32 >> b32;
    assign w32 = a32 << b32;
endmodule
