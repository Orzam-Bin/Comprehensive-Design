module my_gate (a, b, c, y);
    input a;
    input b;
    input c;
    output y;
    
    assign y = a & (b | !c);
endmodule