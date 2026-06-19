// 层次化加法器测试
// full_adder_1bit × 2 → adder_2bit
module full_adder_1bit(a, b, cin, sum, cout);
    input a, b, cin;
    output sum, cout;
    wire axb;
    assign axb = a ^ b;
    assign sum = axb ^ cin;
    assign cout = (a & b) | (axb & cin);
endmodule

module adder_2bit(a, b, sum, cout);
    input [1:0] a, b;
    output [1:0] sum;
    output cout;
    wire carry;
    full_adder_1bit fa0(.a(a[0]), .b(b[0]), .cin(1'b0), .sum(sum[0]), .cout(carry));
    full_adder_1bit fa1(.a(a[1]), .b(b[1]), .cin(carry), .sum(sum[1]), .cout(cout));
endmodule
