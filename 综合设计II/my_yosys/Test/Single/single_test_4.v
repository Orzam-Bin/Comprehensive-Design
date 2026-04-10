// Test 4: operator precedence and nested expressions

module single_test_4;

    reg [3:0] a;
    reg [3:0] b;
    reg [3:0] c;
    wire [3:0] y;

    assign y = (a & b) | (c ^ (a + b));

endmodule