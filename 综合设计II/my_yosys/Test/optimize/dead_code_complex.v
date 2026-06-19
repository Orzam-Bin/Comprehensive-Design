// Dead code elimination test
// Tests: optimizer should remove unused logic
module opt_dead_code(a, b, y_used, y_unused, y_partial);
    input [3:0] a;
    input [3:0] b;
    output [3:0] y_used;
    output [3:0] y_unused;    // This output is never assigned usefully
    output [3:0] y_partial;   // Only part of this chain matters

    wire [3:0] dead1;
    wire [3:0] dead2;
    wire [3:0] alive;
    wire [3:0] partially_dead;

    // Used path
    assign alive = a + b;
    assign y_used = alive;

    // Dead path (not connected to any output)
    assign dead1 = a * b;
    assign dead2 = dead1 + 4'd5;

    // Partially dead: y_unused assigned but never read downstream
    assign y_unused = a ^ b;

    // Partially useful: only y_partial is used, intermediate is dead
    assign partially_dead = a - b;
    assign y_partial = partially_dead + 4'd1;
endmodule
