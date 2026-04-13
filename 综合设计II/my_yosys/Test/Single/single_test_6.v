module basic_ops ( a, b, sum, diff, prod, quot, xor_out, gt_out );
    input [3:0] a;
    input [3:0] b;
    output [7:0] sum;
    output [3:0] diff;
    output [7:0] prod;
    output [3:0] quot;
    output [3:0] xor_out;
    output gt_out;

    assign sum = a + b;      // 加法
    assign diff = a - b;     // 减法
    assign prod = a * b;     // 乘法
    assign quot = a / b;     // 除法
    assign xor_out = a ^ b;  // 异或
    assign gt_out = (a > b); // 比较运算（大于）
endmodule