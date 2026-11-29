const { appendFileSync } = require("node:fs");

appendFileSync(process.env.ORDER_FILE, `${process.argv[2]}\n`);
