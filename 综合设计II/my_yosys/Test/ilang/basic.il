autoidx 1
module \and_test
  wire width 1 \a
  wire width 1 \b
  wire width 1 \tmp_0
  cell $and $cell_0
    connect \A \a
    connect \B \b
    connect \Y \tmp_0
  end
  connect \y \tmp_0
end
