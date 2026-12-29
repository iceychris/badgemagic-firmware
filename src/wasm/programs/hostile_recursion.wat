;; Recurses without end: has to trap before it eats the firmware's stack
(module
  (func $down (param i32) (result i32)
    (i32.add (call $down (i32.add (local.get 0) (i32.const 1))) (i32.const 1)))
  (func (export "frame") (param i32)
    (drop (call $down (local.get 0)))))
