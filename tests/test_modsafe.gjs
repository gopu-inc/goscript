import modsafe as ms

async fn async_sum(left: int, right: int): int {
    ret left + right
}

fn main() {
    lt sum = await async_sum(19, 23)
    if sum != 42 {
        println("FAIL: async function result was " + str(sum))
        ret 1
    }

    lt model = ms::create_model(2, 1)
    lt inputs = ms::zeros(1, 2)

    if model.model == 0 || inputs == 0 {
        println("FAIL: model or input tensor allocation failed")
        ret 1
    }

    ms::set_value(inputs, 0, 0, 0.25)
    ms::set_value(inputs, 0, 1, 0.5)

    lt prediction = model.forward(inputs)
    lt async_prediction = await model.forward_async(inputs)
    if prediction == 0 || async_prediction == 0 {
        println("FAIL: class method inference failed")
        ret 1
    }

    println("OK: class, async method, and await inference passed")
    ms::release_tensor(async_prediction)
    ms::release_tensor(prediction)
    ms::release_tensor(inputs)
    model.release()
    ret 0
}
