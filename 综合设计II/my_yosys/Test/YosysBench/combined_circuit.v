// Combined combinational circuit
// Tests: complex expression combining multiple operators and features
module combined_circuit(a, b, c, d, sel, y1, y2, y3);
    input [3:0] a;
    input [3:0] b;
    input [3:0] c;
    input [3:0] d;
    input sel;
    output [3:0] y1;
    output [3:0] y2;
    output [7:0] y3;

    wire [3:0] add_result;
    wire [3:0] mux_result;
    wire cmp_result;

    // Arithmetic chain
    assign add_result = (a + b) - c;

    // MUX with comparison
    assign cmp_result = (a > b);
    assign mux_result = cmp_result ? add_result : d;

    // Final output with bit manipulation
    assign y1 = mux_result & 4'hF;
    assign y2 = sel ? (mux_result ^ c) : (mux_result | d);
    assign y3 = {y1[3:2], y2[1:0], a[3:0]};
endmodule
