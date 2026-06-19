// Test: Unary operators ~ (bitwise NOT) and ! (logical NOT) mapped to not cells

module single_test_unary_ops;

    wire a;
    wire b;
    wire y;
    wire z;

    assign y = ~a;
    assign z = !b;

endmodule