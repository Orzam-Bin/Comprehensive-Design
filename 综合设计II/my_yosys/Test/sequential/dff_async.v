// 异步复位 D 触发器测试
// always @(posedge clk or posedge rst) if (rst) q <= 0 else q <= d
module dff_async(clk, rst, d, q);
    input clk, rst, d;
    output reg q;
    always @(posedge clk or posedge rst) begin
        if (rst)
            q <= 1'b0;
        else
            q <= d;
    end
endmodule
