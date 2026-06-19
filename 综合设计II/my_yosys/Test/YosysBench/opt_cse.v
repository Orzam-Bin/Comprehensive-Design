// Common subexpression elimination test
// Tests: optimizer should merge identical sub-expressions
module opt_cse(a, b, c, y1, y2, y3, y_merged1, y_merged2);
    input [7:0] a;
    input [7:0] b;
    input [7:0] c;
    output [7:0] y1;
    output [7:0] y2;
    output [7:0] y3;
    output [7:0] y_merged1;
    output [7:0] y_merged2;

    wire [7:0] common_expr;

    // Common subexpression: a + b used multiple times
    assign common_expr = a + b;

    assign y1 = common_expr + c;
    assign y2 = common_expr - c;
    assign y3 = common_expr;

    // Another common subexpression pattern (duplicated AND)
    assign y_merged1 = (a & b) ^ c;
    assign y_merged2 = (a & b) | c;
endmodule
