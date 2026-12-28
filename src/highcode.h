#ifndef __HIGHCODE_H__
#define __HIGHCODE_H__

#ifndef __ASSEMBLER__
// Place each __HIGH_CODE function in its own section so --gc-sections can drop unused ones
#define __HIGH_CODE_SEC2(n) ".highcode." #n
#define __HIGH_CODE_SEC(n)  __HIGH_CODE_SEC2(n)
#define __HIGH_CODE         __attribute__((section(__HIGH_CODE_SEC(__COUNTER__))))
#endif

#endif /* __HIGHCODE_H__ */
