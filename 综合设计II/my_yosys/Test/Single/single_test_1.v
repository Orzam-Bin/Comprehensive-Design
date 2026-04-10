// Test 1: module + multi-width arithmetic expression

module single_test_1;

    reg [7:0] a;
    reg [7:0] b;
    wire [7:0] c;

    assign c = (a + b) - 8'b00001111;

endmodule