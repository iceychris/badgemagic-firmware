;; Falling drops. Each column keeps its drop position in a 44 byte memory,
;; declared with the custom-page-sizes proposal so it does not cost 64 KB.
(module
  (import "badge" "set" (func $set (param i32 i32 i32)))
  (import "badge" "rand" (func $rand (result i32)))
  (memory 44 44 (pagesize 1))
  (global $next_step (mut i32) (i32.const 0))

  (func (export "frame") (param $t i32)
    (local $x i32) (local $y i32) (local $step i32)
    (local.set $step (i32.ge_u (local.get $t) (global.get $next_step)))
    (if (local.get $step) (then
      (global.set $next_step (i32.add (local.get $t) (i32.const 80)))))
    (loop $cols
      ;; 0 = no drop, otherwise the row of its head plus one
      (local.set $y (i32.load8_u (local.get $x)))
      (if (local.get $step) (then
        (if (local.get $y)
          (then (local.set $y (i32.rem_u (i32.add (local.get $y) (i32.const 1)) (i32.const 15))))
          (else (local.set $y (i32.eqz (i32.and (call $rand) (i32.const 15))))))
        (i32.store8 (local.get $x) (local.get $y))))
      (if (local.get $y) (then
        ;; the host ignores the parts of the drop that are off the display
        (call $set (local.get $x) (i32.sub (local.get $y) (i32.const 1)) (i32.const 1))
        (call $set (local.get $x) (i32.sub (local.get $y) (i32.const 2)) (i32.const 1))
        (call $set (local.get $x) (i32.sub (local.get $y) (i32.const 3)) (i32.const 1))))
      (br_if $cols (i32.lt_u
        (local.tee $x (i32.add (local.get $x) (i32.const 1))) (i32.const 44))))))
