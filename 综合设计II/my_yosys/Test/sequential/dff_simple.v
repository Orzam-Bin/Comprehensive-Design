// 基础 D 触发器测试
// always @(posedge clk) q <= d
module dff_simple(clk, d, q);
    input clk, d;
    output reg q;
    always @(posedge clk) begin
        q <= d;
    end
endmodule
