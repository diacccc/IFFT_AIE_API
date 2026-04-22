module attributes {llvm.target_triple = "aie2p"} {
  llvm.mlir.global external @inInput_cons_buff_1() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @inInput_cons_buff_0() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @memInput_cons_buff_1() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @memInput_cons_buff_0() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @memOutput_buff_1() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @memOutput_buff_0() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @memOutput_cons_buff_1() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @memOutput_cons_buff_0() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.func @debug_i32(i32) attributes {sym_visibility = "private"}
  llvm.func @llvm.aie2p.put.ms(i32, i32) attributes {sym_visibility = "private"}
  llvm.func @llvm.aie2p.get.ss() -> !llvm.struct<(i32, i32)> attributes {sym_visibility = "private"}
  llvm.func @llvm.aie2p.mcd.write.vec(vector<16xi32>, i32) attributes {sym_visibility = "private"}
  llvm.func @llvm.aie2p.scd.read.vec(i32) -> vector<16xi32> attributes {sym_visibility = "private"}
  llvm.func @llvm.aie2p.acquire(i32, i32) attributes {sym_visibility = "private"}
  llvm.func @llvm.aie2p.release(i32, i32) attributes {sym_visibility = "private"}
  llvm.mlir.global external @outOutput_cons() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @outOutput() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @memOutput_cons() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @memOutput() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @memInput_cons() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @memInput() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @inInput_cons() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.mlir.global external @inInput() {addr_space = 0 : i32} : !llvm.array<5120 x i16>
  llvm.func @fft_stockham_f32(!llvm.ptr, !llvm.ptr) attributes {sym_visibility = "private"}
  llvm.func @core_0_2() {
    %0 = llvm.mlir.addressof @memInput_cons_buff_1 : !llvm.ptr
    %1 = llvm.mlir.addressof @memOutput_buff_1 : !llvm.ptr
    %2 = llvm.mlir.addressof @memInput_cons_buff_0 : !llvm.ptr
    %3 = llvm.mlir.addressof @memOutput_buff_0 : !llvm.ptr
    %4 = llvm.mlir.constant(51 : i32) : i32
    %5 = llvm.mlir.constant(48 : i32) : i32
    %6 = llvm.mlir.constant(49 : i32) : i32
    %7 = llvm.mlir.constant(50 : i32) : i32
    %8 = llvm.mlir.constant(1 : i32) : i32
    %9 = llvm.mlir.constant(-1 : i32) : i32
    %10 = llvm.mlir.constant(0 : index) : i64
    %11 = llvm.mlir.constant(4294967294 : index) : i64
    %12 = llvm.mlir.constant(2 : index) : i64
    llvm.br ^bb1(%10 : i64)
  ^bb1(%13: i64):  // 2 preds: ^bb0, ^bb2
    %14 = llvm.icmp "slt" %13, %11 : i64
    llvm.cond_br %14, ^bb2, ^bb3
  ^bb2:  // pred: ^bb1
    llvm.call @llvm.aie2p.acquire(%7, %9) : (i32, i32) -> ()
    llvm.call @llvm.aie2p.acquire(%6, %9) : (i32, i32) -> ()
    %15 = llvm.getelementptr %3[0, 0] : (!llvm.ptr) -> !llvm.ptr, !llvm.array<5120 x i16>
    %16 = llvm.getelementptr %2[0, 0] : (!llvm.ptr) -> !llvm.ptr, !llvm.array<5120 x i16>
    llvm.call @fft_stockham_f32(%16, %15) : (!llvm.ptr, !llvm.ptr) -> ()
    llvm.call @llvm.aie2p.release(%5, %8) : (i32, i32) -> ()
    llvm.call @llvm.aie2p.release(%4, %8) : (i32, i32) -> ()
    llvm.call @llvm.aie2p.acquire(%7, %9) : (i32, i32) -> ()
    llvm.call @llvm.aie2p.acquire(%6, %9) : (i32, i32) -> ()
    %17 = llvm.getelementptr %1[0, 0] : (!llvm.ptr) -> !llvm.ptr, !llvm.array<5120 x i16>
    %18 = llvm.getelementptr %0[0, 0] : (!llvm.ptr) -> !llvm.ptr, !llvm.array<5120 x i16>
    llvm.call @fft_stockham_f32(%18, %17) : (!llvm.ptr, !llvm.ptr) -> ()
    llvm.call @llvm.aie2p.release(%5, %8) : (i32, i32) -> ()
    llvm.call @llvm.aie2p.release(%4, %8) : (i32, i32) -> ()
    %19 = llvm.add %13, %12 : i64
    llvm.br ^bb1(%19 : i64)
  ^bb3:  // pred: ^bb1
    llvm.call @llvm.aie2p.acquire(%7, %9) : (i32, i32) -> ()
    llvm.call @llvm.aie2p.acquire(%6, %9) : (i32, i32) -> ()
    %20 = llvm.getelementptr %3[0, 0] : (!llvm.ptr) -> !llvm.ptr, !llvm.array<5120 x i16>
    %21 = llvm.getelementptr %2[0, 0] : (!llvm.ptr) -> !llvm.ptr, !llvm.array<5120 x i16>
    llvm.call @fft_stockham_f32(%21, %20) : (!llvm.ptr, !llvm.ptr) -> ()
    llvm.call @llvm.aie2p.release(%5, %8) : (i32, i32) -> ()
    llvm.call @llvm.aie2p.release(%4, %8) : (i32, i32) -> ()
    llvm.return
  }
}

