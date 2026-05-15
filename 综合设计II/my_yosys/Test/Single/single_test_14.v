// CSE Test: Common subexpressions that can be reused vs cannot be reused in assignment expressions
module single_test_cse;
    wire a;
    wire b;
    wire y1;
    wire y2;
    wire y3;
    wire z1;
    wire z2;

    // Can be merged: and can be reused
    assign y1 = a & b;
    assign y2 = a & b;
    assign y3 = y1 | y2;

    // Cannot be merged: sub is not reusable
    assign z1 = a - b;
    assign z2 = a - b;
endmodule