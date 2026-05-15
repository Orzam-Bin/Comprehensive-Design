module pm_only(a, y);
  input a;
  output y;

  // 互补律：a & ~a => 0
  assign y = a & ~a;
endmodule