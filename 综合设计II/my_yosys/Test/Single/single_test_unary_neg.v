// Test: Unary minus (negation) and unary plus operators

module single_test_unary_neg;
    wire [3:0] a;
    wire [3:0] neg_a;
    wire [3:0] pos_a;

    assign neg_a = -a;      // unary minus
    assign pos_a = +a;      // unary plus (identity)

endmodule
