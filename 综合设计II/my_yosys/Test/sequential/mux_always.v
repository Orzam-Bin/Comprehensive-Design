// 组合逻辑 always 块 if-else 链测试
// 等效于 assign y = sel ? a : b
module mux_always(sel, a, b, y);
    input sel, a, b;
    output reg y;
    always @(*) begin
        if (sel)
            y = a;
        else
            y = b;
    end
endmodule
