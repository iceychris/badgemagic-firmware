;; Asks for a 64 KB page, twice the RAM of the chip
(module
  (memory 1)
  (func (export "frame") (param i32)
    (i32.store (i32.const 60000) (local.get 0))))
