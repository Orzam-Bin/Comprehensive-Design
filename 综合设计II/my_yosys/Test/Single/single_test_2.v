// Test 2: chained combinational assignments

module single_test_2;

    wire a;
    wire b;
    wire c;
    wire d;

    assign b = a;
    assign c = b;
    assign d = c & a;

endmodule