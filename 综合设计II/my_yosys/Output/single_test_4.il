autoidx 1
module \single_test_4
  wire \a
  wire \b
  wire \c
  wire \y
  wire \tmp_0
  wire \tmp_1
  wire \tmp_2
  wire \tmp_3
  cell $and $my_cell_0
    connect \A \a
    connect \B \b
    connect \Y \tmp_0
  end
  cell $add $my_cell_1
    connect \A \a
    connect \B \b
    connect \Y \tmp_1
  end
  cell $xor $my_cell_2
    connect \A \c
    connect \B \tmp_1
    connect \Y \tmp_2
  end
  cell $or $my_cell_3
    connect \A \tmp_0
    connect \B \tmp_2
    connect \Y \tmp_3
  end
  cell $_BUF_ $my_cell_4
    connect \Y \y
    connect \A \tmp_3
  end
end
