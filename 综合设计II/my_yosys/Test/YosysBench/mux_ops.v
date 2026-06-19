// MUX / ternary operator test (verifies Bug 1 fix)
// Tests: ?:, nested MUX, constant-select MUX
module mux_ops(sel, a, b, c, d,
               y_simple, y_nested, y_const0, y_const1,
               y_same, y_wide);
    input sel;
    input [3:0] a;
    input [3:0] b;
    input [3:0] c;
    input [3:0] d;
    output [3:0] y_simple;
    output [3:0] y_nested;
    output [3:0] y_const0;
    output [3:0] y_const1;
    output [3:0] y_same;
    output [3:0] y_wide;

    // Simple MUX: sel ? a : b
    assign y_simple = sel ? a : b;

    // Nested MUX: sel ? (sel ? c : d) : b
    assign y_nested = sel ? (sel ? c : d) : b;

    // Constant-select MUX: should optimize to b (false branch)
    assign y_const0 = 1'b0 ? a : b;

    // Constant-select MUX: should optimize to a (true branch)
    assign y_const1 = 1'b1 ? a : b;

    // MUX with identical branches: sel ? a : a
    assign y_same = sel ? a : a;

    // Wide MUX
    assign y_wide = a ? b : c;
endmodule
