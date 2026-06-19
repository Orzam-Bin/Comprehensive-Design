// Test 5: combinational dependency graph

module single_test_5;

    wire a;
    wire b;
    wire c;
    wire d;
    wire e;

    assign b = a;
    assign c = b & a;
    assign d = c | b;
    assign e = d ^ a;

endmodule