autoidx 1
module \single_test_5
  wire \a
  wire \b
  wire \c
  wire \d
  wire \tmp_0
  wire \tmp_1
  wire \e
  wire \tmp_2
  cell $_BUF_ $my_cell_0
    connect \Y \b
    connect \A \a
  end
  cell $and $my_cell_1
    connect \A \b
    connect \B \a
    connect \Y \tmp_0
  end
  cell $_BUF_ $my_cell_2
    connect \Y \c
    connect \A \tmp_0
  end
  cell $or $my_cell_3
    connect \A \c
    connect \B \b
    connect \Y \tmp_1
  end
  cell $_BUF_ $my_cell_4
    connect \Y \d
    connect \A \tmp_1
  end
  cell $xor $my_cell_5
    connect \A \d
    connect \B \a
    connect \Y \tmp_2
  end
  cell $_BUF_ $my_cell_6
    connect \Y \e
    connect \A \tmp_2
  end
end
