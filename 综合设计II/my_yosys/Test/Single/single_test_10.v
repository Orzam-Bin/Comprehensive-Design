// Test: 位宽声明（向量声明）

module single_test_vector_decl;

    input [7:0] data, addr;
    output [7:0] out;

    assign out = data & addr;

endmodule