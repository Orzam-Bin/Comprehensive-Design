autoidx 1
module \single_test_1
  wire \a
  wire \b
  wire \c
  wire \tmp_0
  wire \tmp_1
  cell $add $my_cell_0
    connect \A \a
    connect \B \b
    connect \Y \tmp_0
  end
  cell $sub $my_cell_1
    connect \A \tmp_0
    connect \B \8'b00001111
    connect \Y \tmp_1
  end
  cell $_BUF_ $my_cell_2
    connect \Y \c
    connect \A \tmp_1
  end
end
