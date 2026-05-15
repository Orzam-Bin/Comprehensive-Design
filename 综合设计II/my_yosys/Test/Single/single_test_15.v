module single_test_15(a, b);
    input a;
    input b;
    wire na;
    wire y_and1;
    wire y_and2;
    wire y_and3;
    wire y_and4;
    wire y_or1;
    wire y_or2;
    wire y_notnot;
    wire y_xor1;
    wire y_xor2;
    wire y_xor3;

    // a & 1 -> a
    assign y_and1 = a & 1;
    // a & 0 -> 0
    assign y_and2 = a & 0;
    // a & a -> a
    assign y_and3 = a & a;
    // a & ~a -> 0
    assign na = ~a;
    assign y_and4 = a & na;

    // a | 0 -> a ; a | 1 -> 1 ; duplicate to exercise more
    assign y_or1 = a | 0;
    assign y_or2 = a | 1;

    // ~(~b) -> b
    assign y_notnot = ~ (~ b);

    // xor cases
    assign y_xor1 = a ^ a;
    assign y_xor2 = a ^ 0;
    assign y_xor3 = a ^ 1;
endmodule