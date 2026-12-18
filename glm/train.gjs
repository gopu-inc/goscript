import fs
import nn
import tensor

fn main() {
    let data_path = "glm/data/train.jsonl"
    let model_path = "glm/linear.gsm"
    if fs::exists(data_path) == false {
        println("Dataset missing. Run: ./build/bin/gd glm/generate_dataset.gjs")
        ret 1
    }

    muts model = nn::dense(2, 1)
    if model == 0 {
        println("ERROR: could not create the dense model")
        ret 1
    }

    muts loss = nn::train_file(model, data_path, 2, 1, 400, 0.2)
    if loss < 0.0 {
        println("ERROR: model training failed")
        tensor::release(model)
        ret 1
    }
    println("Final MSE: " + str(loss))

    muts sample = tensor::zeros(1, 2)
    if sample == 0 {
        println("ERROR: could not create the inference tensor")
        tensor::release(model)
        ret 1
    }
    tensor::set(sample, 0, 0, 0.25)
    tensor::set(sample, 0, 1, 0.5)

    muts prediction = nn::forward(model, sample)
    if prediction == 0 {
        println("ERROR: model inference failed")
        tensor::release(sample)
        tensor::release(model)
        ret 1
    }
    println("Prediction for x=0.25, z=0.5: " + str(tensor::get(prediction, 0, 0)))

    if nn::save_model(model, model_path) == 0 {
        println("ERROR: could not save model to " + model_path)
        tensor::release(prediction)
        tensor::release(sample)
        tensor::release(model)
        ret 1
    }
    println("Saved model to " + model_path)

    tensor::release(prediction)
    tensor::release(sample)
    tensor::release(model)
}
