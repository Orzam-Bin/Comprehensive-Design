// Test 3: bit slicing + concatenation

module single_test_3;

    reg [7:0] a;
    wire [3:0] high;
    wire [3:0] low;
    wire [7:0] out;

    assign high = a[7:4];
    assign low  = a[3:0];
    assign out  = {high, low};

endmodule