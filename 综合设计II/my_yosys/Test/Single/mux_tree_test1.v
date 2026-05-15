module muxtree_test ( a, b, c, d, y1, y2, y3, y4 );
    input  [3:0] a;
    input  [3:0] b;
    input  [3:0] c;
    input  [3:0] d;
    output [3:0] y1;
    output [3:0] y2;
    output [3:0] y3;
    output [3:0] y4;

    wire   [3:0] w1;

   assign y1 = a ? (a ? b : c) : d;
   assign y2 = 1'b0 ? b : c;
   assign y3 = 1'b1 ? b : c; 
   assign y4 = a ? b : b;