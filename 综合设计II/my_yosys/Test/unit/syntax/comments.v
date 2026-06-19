// Test: Single-line // and block /* */ comments support

module single_test_comments;

    // This is a commented line, not an assign statement
    // assign x = a;

    /* Block comment start
       assign y = b;
       assign z = c;
    */

    wire a;
    wire b;
    wire c;
    wire out;

    assign out = a & b; // valid code

endmodule