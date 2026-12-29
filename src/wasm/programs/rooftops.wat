;; A critter with a scarf leaps from roof to roof while the town scrolls by and
;; catches the sparks above the gaps. Everything follows from the time alone:
;; a house and the gap after it are 11 columns, which is one leap of 660 ms.
;; The height of a house, 0 to 3 rows and a roof, is its number scrambled by a
;; multiplication. That is written out three times, a function costs more RAM.
(module
  (import "badge" "set" (func $set (param i32 i32 i32)))

  (func (export "frame") (param $t i32)
    (local $x i32) (local $y i32) (local $c i32) (local $n i32)
    (local $u i32) (local $feet i32)
    ;; $u = time since the leap began, $n = the house it began on
    (local.set $u (i32.rem_u (local.get $t) (i32.const 660)))
    (local.set $n (i32.add (i32.div_u (local.get $t) (i32.const 660)) (i32.const 1)))
    ;; from one roof to the next, plus an arc of 5 rows
    (local.set $feet (i32.sub (i32.const 9) (i32.div_u
      (i32.add
        (i32.mul
          (i32.shr_u (i32.mul (local.get $n) (i32.const 0x9E3779B1)) (i32.const 30))
          (local.tee $c (i32.sub (i32.const 660) (local.get $u))))
        (i32.mul (local.get $u) (i32.add
          (i32.shr_u (i32.mul (i32.add (local.get $n) (i32.const 1))
            (i32.const 0x9E3779B1)) (i32.const 30))
          (i32.div_u (local.get $c) (i32.const 33)))))
      (i32.const 660))))

    ;; $n = house at the left edge, $c = column within it. Both are counted
    ;; along: a division costs as much fuel as 800 additions
    (local.set $n (i32.div_u (local.tee $c (i32.div_u (local.get $t) (i32.const 60)))
      (i32.const 11)))
    (local.set $c (i32.sub (local.get $c) (i32.mul (local.get $n) (i32.const 11))))
    (loop $cols
      (if (i32.lt_u (local.get $c) (i32.const 8)) (then
        (local.set $y (i32.sub (i32.const 10) (i32.shr_u
          (i32.mul (local.get $n) (i32.const 0x9E3779B1)) (i32.const 30))))
        ;; the roof, then walls (columns 0 and 7) and windows (2 and 5)
        (call $set (local.get $x) (local.get $y) (i32.const 1))
        (loop $rows
          (call $set (local.get $x) (local.tee $y (i32.add (local.get $y) (i32.const 1)))
            (i32.and (i32.shr_u (i32.const 0xA5) (local.get $c)) (i32.const 1)))
          (br_if $rows (i32.lt_u (local.get $y) (i32.const 11))))))
      ;; a spark, gone once the critter has passed it
      (if (i32.eq (local.get $c) (i32.const 9)) (then
        (call $set (local.get $x) (i32.const 1) (i32.gt_u (local.get $x) (i32.const 15)))))
      ;; the critter stays at columns 14 and 15
      (if (i32.eq (i32.shr_u (local.get $x) (i32.const 1)) (i32.const 7)) (then
        (call $set (local.get $x) (local.get $feet) (i32.const 1))
        (call $set (local.get $x) (i32.sub (local.get $feet) (i32.const 1)) (i32.const 1))))
      (if (i32.eq (local.tee $c (i32.add (local.get $c) (i32.const 1))) (i32.const 11)) (then
        (local.set $c (i32.const 0))
        (local.set $n (i32.add (local.get $n) (i32.const 1)))))
      (br_if $cols (i32.lt_u
        (local.tee $x (i32.add (local.get $x) (i32.const 1))) (i32.const 44))))
    ;; the scarf hangs down on the way up and flies up on the way down
    (call $set (i32.const 13) (i32.add (local.get $feet)
      (i32.sub (i32.const 1) (i32.div_u (local.get $u) (i32.const 220)))) (i32.const 1))))
