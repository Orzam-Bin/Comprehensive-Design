autoidx 1
module \mux_test
  wire width 1 \sel
  wire width 1 \a
  wire width 1 \b
  wire width 1 \tmp_0
  cell $mux $cell_0
    parameter WIDTH 1
    parameter A_WIDTH 1
    parameter B_WIDTH 1
    connect \S \sel
    connect \A \b
    connect \B \a
    connect \Y \tmp_0
  end
  connect \y \tmp_0
end
