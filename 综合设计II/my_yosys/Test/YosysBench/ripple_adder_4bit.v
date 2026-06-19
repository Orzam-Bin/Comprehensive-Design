// 4-bit Ripple Carry Adder
// Chain of 4 full adders using pure assign
module ripple_adder_4bit(a, b, c_in, s, c_out);
    input [3:0] a;
    input [3:0] b;
    input c_in;
    output [3:0] s;
    output c_out;

    wire c0, c1, c2;
    wire s0_xor, s1_xor, s2_xor, s3_xor;
    wire c0_and1, c0_and2, c1_and1, c1_and2, c2_and1, c2_and2, c3_and1, c3_and2;

    // Bit 0
    assign s0_xor = a[0] ^ b[0];
    assign s[0] = s0_xor ^ c_in;
    assign c0_and1 = c_in & s0_xor;
    assign c0_and2 = a[0] & b[0];
    assign c0 = c0_and1 | c0_and2;

    // Bit 1
    assign s1_xor = a[1] ^ b[1];
    assign s[1] = s1_xor ^ c0;
    assign c1_and1 = c0 & s1_xor;
    assign c1_and2 = a[1] & b[1];
    assign c1 = c1_and1 | c1_and2;

    // Bit 2
    assign s2_xor = a[2] ^ b[2];
    assign s[2] = s2_xor ^ c1;
    assign c2_and1 = c1 & s2_xor;
    assign c2_and2 = a[2] & b[2];
    assign c2 = c2_and1 | c2_and2;

    // Bit 3
    assign s3_xor = a[3] ^ b[3];
    assign s[3] = s3_xor ^ c2;
    assign c3_and1 = c2 & s3_xor;
    assign c3_and2 = a[3] & b[3];
    assign c_out = c3_and1 | c3_and2;
endmodule
