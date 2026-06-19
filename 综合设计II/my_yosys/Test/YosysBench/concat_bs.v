// Concatenation and bit-select test
// Tests: {}, bit-select [msb:lsb]
module concat_bs(a, b, y_concat, y_bs_hi, y_bs_lo, y_concat_bs);
    input [3:0] a;
    input [3:0] b;
    output [7:0] y_concat;
    output [1:0] y_bs_hi;
    output [1:0] y_bs_lo;
    output [7:0] y_concat_bs;

    // Simple concatenation
    assign y_concat = {a, b};

    // Bit-select: high bits
    assign y_bs_hi = a[3:2];

    // Bit-select: low bits
    assign y_bs_lo = a[1:0];

    // Concatenation of bit-selects
    assign y_concat_bs = {a[3:2], b[1:0], a[1:0], b[3:2]};
endmodule
