;; Rings spreading from the centre of the display, one draw call per LED
(module
  (import "badge" "set" (func $set (param i32 i32 i32)))
  (func (export "frame") (param $t i32)
    (local $x i32) (local $y i32) (local $dx i32) (local $dy i32)
    (loop $rows
      (local.set $x (i32.const 0))
      (loop $cols
        ;; distances in half LEDs, so the centre lies between LEDs
        (local.set $dx (i32.sub (i32.shl (local.get $x) (i32.const 1)) (i32.const 43)))
        (local.set $dy (i32.sub (i32.shl (local.get $y) (i32.const 1)) (i32.const 10)))
        (call $set (local.get $x) (local.get $y)
          (i32.lt_u
            (i32.and
              (i32.sub
                (i32.shr_u
                  (i32.add
                    (i32.mul (local.get $dx) (local.get $dx))
                    (i32.mul (local.get $dy) (local.get $dy)))
                  (i32.const 5))
                (i32.shr_u (local.get $t) (i32.const 6)))
              (i32.const 7))
            (i32.const 3)))
        (br_if $cols (i32.lt_u
          (local.tee $x (i32.add (local.get $x) (i32.const 1))) (i32.const 44))))
      (br_if $rows (i32.lt_u
        (local.tee $y (i32.add (local.get $y) (i32.const 1))) (i32.const 11))))))
