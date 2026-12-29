;; Draws half a frame, then divides by zero
(module
  (import "badge" "set" (func $set (param i32 i32 i32)))
  (func (export "frame") (param $t i32)
    (local $x i32)
    (loop $cols
      (call $set (local.get $x) (i32.const 5) (i32.const 1))
      (br_if $cols (i32.lt_u
        (local.tee $x (i32.add (local.get $x) (i32.const 1))) (i32.const 22))))
    (drop (i32.div_u (local.get $t) (i32.const 0)))))
