module muxtree_test
  wire a
  wire b
  wire c
  wire d
  wire y1
  wire y2
  wire y3
  wire y4
  wire w1
  wire tmp_0
  wire tmp_1
  wire tmp_2
  wire tmp_3
  wire tmp_4
  cell $mux {A=b, B=c, S=a, Y=tmp_0}
  cell $mux {A=tmp_0, B=d, S=a, Y=tmp_1}
  cell assign {lhs=y1, rhs=tmp_1}
  cell $mux {A=b, B=c, S=1'b0, Y=tmp_2}
  cell assign {lhs=y2, rhs=tmp_2}
  cell $mux {A=b, B=c, S=1'b1, Y=tmp_3}
  cell assign {lhs=y3, rhs=tmp_3}
  cell $mux {A=b, B=b, S=a, Y=tmp_4}
  cell assign {lhs=y4, rhs=tmp_4}
endmodule

