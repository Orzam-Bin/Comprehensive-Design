// Test: 注释处理（单行 // 和块注释 /* */ 应被忽略）

module single_test_comments;

    // 这一行被注释，以下 assign 应被忽略
    // assign x = a;

    /* 块注释开始
       assign y = b;
       assign z = c;
    */

    wire a;
    wire b;
    wire c;
    wire out;

    assign out = a & b; // 有效赋值

endmodule