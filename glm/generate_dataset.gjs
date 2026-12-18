import fs

fn main() {
    let data_dir = "glm/data"
    let data_path = "glm/data/train.jsonl"

    if fs::exists(data_dir) == false {
        if fs::mkdir(data_dir) == false {
            println("ERROR: cannot create " + data_dir)
            ret 1
        }
    }

    if fs::write(data_path, "") == false {
        println("ERROR: cannot create " + data_path)
        ret 1
    }

    muts i = 0
    while i < 100000 {
        let x1 = (i % 997 + 1) / 998.0
        let x2 = ((i * 37 + 17) % 991) / 991.0
        let target = 2.0 * x1 - 1.5 * x2 + 0.75
        let row = "{\"x\":" + str(x1) + ",\"z\":" + str(x2) + ",\"y\":" + str(target) + "}\n"

        if fs::append(data_path, row) == false {
            println("ERROR: failed while writing dataset row " + str(i))
            ret 1
        }
        if i > 0 && i % 10000 == 0 {
            println("Generated " + str(i) + " rows")
        }
        i = i + 1
    }

    println("Generated 100000 rows in " + data_path)
}
