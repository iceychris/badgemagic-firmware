;; Never returns: has to be stopped by the fuel limit
(module
  (func (export "frame") (param i32)
    (loop $forever (br $forever))))
