// 简单模块实例化测试
// and_gate 被 top 实例化
module and_gate(a, b, y);
    input a, b;
    output y;
    assign y = a & b;
endmodule

module top(a, b, c, y);
    input a, b, c;
    output y;
    wire and_out;
    and_gate u1(.a(a), .b(b), .y(and_out));
    assign y = and_out | c;
endmodule
