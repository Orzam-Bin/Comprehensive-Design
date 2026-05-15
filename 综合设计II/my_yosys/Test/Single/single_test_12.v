// Test: Equality / Relational Operators (== != > <= < >=)

module single_test_eq_rel;

    wire a;
    wire b;
    wire e;
    wire f;
    wire g;
    wire h;

    assign e = (a == b);
    assign f = (a != b);
    assign g = (a > b);
    assign h = (a <= b);

endmodule