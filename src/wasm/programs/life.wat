;; Conway's Game of Life. The previous frame, read back through badge.get, is
;; the only state besides two globals. Cells beyond the edge read as dead.
(module
  (import "badge" "set" (func $set (param i32 i32 i32)))
  (import "badge" "get" (func $get (param i32 i32) (result i32)))
  (import "badge" "rand" (func $rand (result i32)))
  (global $next_step (mut i32) (i32.const 0))
  (global $generation (mut i32) (i32.const 0))

  (func $neighbours (param $x i32) (param $y i32) (result i32)
    (local $l i32) (local $r i32) (local $u i32) (local $d i32)
    (local.set $l (i32.sub (local.get $x) (i32.const 1)))
    (local.set $r (i32.add (local.get $x) (i32.const 1)))
    (local.set $u (i32.sub (local.get $y) (i32.const 1)))
    (local.set $d (i32.add (local.get $y) (i32.const 1)))
    (i32.add (i32.add (i32.add (i32.add (i32.add (i32.add (i32.add
      (call $get (local.get $l) (local.get $u))
      (call $get (local.get $x) (local.get $u)))
      (call $get (local.get $r) (local.get $u)))
      (call $get (local.get $l) (local.get $y)))
      (call $get (local.get $r) (local.get $y)))
      (call $get (local.get $l) (local.get $d)))
      (call $get (local.get $x) (local.get $d)))
      (call $get (local.get $r) (local.get $d))))

  (func (export "frame") (param $t i32)
    (local $x i32) (local $y i32) (local $n i32)
    (local $step i32) (local $seed i32)
    (local.set $step (i32.ge_u (local.get $t) (global.get $next_step)))
    ;; a fresh random field at the start and every 150 generations
    (local.set $seed (i32.and (local.get $step)
      (i32.eqz (i32.rem_u (global.get $generation) (i32.const 150)))))
    (if (local.get $step) (then
      (global.set $next_step (i32.add (local.get $t) (i32.const 150)))
      (global.set $generation (i32.add (global.get $generation) (i32.const 1)))))
    (loop $rows
      (local.set $x (i32.const 0))
      (loop $cols
        (local.set $n (call $get (local.get $x) (local.get $y)))
        (if (local.get $seed)
          (then (local.set $n (i32.eqz (i32.and (call $rand) (i32.const 3)))))
          (else (if (local.get $step) (then
            ;; alive next with 3 neighbours, or with 2 when alive now
            (local.set $n (i32.eq (i32.const 3)
              (i32.or (call $neighbours (local.get $x) (local.get $y)) (local.get $n))))))))
        (call $set (local.get $x) (local.get $y) (local.get $n))
        (br_if $cols (i32.lt_u
          (local.tee $x (i32.add (local.get $x) (i32.const 1))) (i32.const 44))))
      (br_if $rows (i32.lt_u
        (local.tee $y (i32.add (local.get $y) (i32.const 1))) (i32.const 11))))))
