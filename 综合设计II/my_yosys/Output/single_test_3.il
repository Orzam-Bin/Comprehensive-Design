autoidx 1
module \single_test_3
  wire \a
  wire \high
  wire \low
  wire \tmp_0
  wire \tmp_1
  wire \out
  wire \tmp_2
  cell $$_SLICE_ $my_cell_0
    parameter OFFSET 4
    parameter Y_WIDTH 4
    connect \A \a
    connect \Y \tmp_0
  end
  cell $_BUF_ $my_cell_1
    connect \Y \high
    connect \A \tmp_0
  end
  cell $$_SLICE_ $my_cell_2
    parameter OFFSET 0
    parameter Y_WIDTH 4
    connect \A \a
    connect \Y \tmp_1
  end
  cell $_BUF_ $my_cell_3
    connect \Y \low
    connect \A \tmp_1
  end
  cell $$_CONCAT_ $my_cell_4
    connect \A \high
    connect \B \low
    connect \Y \tmp_2
  end
  cell $_BUF_ $my_cell_5
    connect \Y \out
    connect \A \tmp_2
  end
end
