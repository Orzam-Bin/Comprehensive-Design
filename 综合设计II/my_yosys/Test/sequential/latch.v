// 组合逻辑 always 块 (锁存器行为) 测试
// always @(*) if (en) q = d
module simple_latch(en, d, q);
    input en, d;
    output reg q;
    always @(*) begin
        if (en)
            q = d;
    end
endmodule
