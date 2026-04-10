autoidx 1
module \single_test_2
  wire \a
  wire \b
  wire \c
  wire \d
  wire \tmp_0
  cell $_BUF_ $my_cell_0
    connect \Y \b
    connect \A \a
  end
  cell $_BUF_ $my_cell_1
    connect \Y \c
    connect \A \b
  end
  cell $and $my_cell_2
    connect \A \c
    connect \B \a
    connect \Y \tmp_0
  end
  cell $_BUF_ $my_cell_3
    connect \Y \d
    connect \A \tmp_0
  end
end
