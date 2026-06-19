// Half Adder (source: shivamsingha/hardware-lab-verilog)
// Pure assign-based combinational design
module half_adder(a, b, s, c);
    input a;
    input b;
    output s;
    output c;

    assign s = a ^ b;
    assign c = a & b;
endmodule
