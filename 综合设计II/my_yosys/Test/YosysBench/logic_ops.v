// Logical operators test
// Tests: &&, ||, !
module logic_ops(a, b, c, y_and, y_or, y_not);
    input a;
    input b;
    input c;
    output y_and;
    output y_or;
    output y_not;

    assign y_and = a && b;
    assign y_or  = a || b;
    assign y_not = !c;
endmodule
