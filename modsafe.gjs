golem modsafe

import nn
import tensor

pub fn new_model(input_size: int, output_size: int): int {
    ret nn::dense(input_size, output_size)
}

pub fn forward(model: int, inputs: int): int {
    ret nn::forward(model, inputs)
}

pub fn train_file(model: int, path: string, input_size: int, target_size: int,
                  epochs: int, learning_rate: float): float {
    ret nn::train_file(model, path, input_size, target_size, epochs, learning_rate)
}

pub fn train_text(model: int, source: string, input_size: int, target_size: int,
                  epochs: int, learning_rate: float): float {
    ret nn::train_text(model, source, input_size, target_size, epochs, learning_rate)
}

pub fn save_model(model: int, path: string): int {
    ret nn::save_model(model, path)
}

pub fn release_model(model: int): int {
    ret tensor::release(model)
}

pub fn zeros(rows: int, columns: int): int {
    ret tensor::zeros(rows, columns)
}

pub fn random_tensor(rows: int, columns: int): int {
    ret tensor::rand(rows, columns)
}

pub fn set_value(value: int, row: int, column: int, item: float): int {
    ret tensor::set(value, row, column, item)
}

pub fn get_value(value: int, row: int, column: int): float {
    ret tensor::get(value, row, column)
}

pub fn add(left: int, right: int): int {
    ret tensor::add(left, right)
}

pub fn multiply(left: int, right: int): int {
    ret tensor::multiply(left, right)
}

pub fn matmul(left: int, right: int): int {
    ret tensor::matmul(left, right)
}

pub fn relu(value: int): int {
    ret tensor::relu(value)
}

pub fn sigmoid(value: int): int {
    ret tensor::sigmoid(value)
}

pub fn release_tensor(value: int): int {
    ret tensor::release(value)
}

struct Model {
    model: int
}

impl Model {
    pub fn forward(self, inputs: int): int {
        ret forward(self.model, inputs)
    }

    pub async fn forward_async(self, inputs: int): int {
        ret forward(self.model, inputs)
    }

    pub fn train_file(self, path: string, input_size: int, target_size: int,
                      epochs: int, learning_rate: float): float {
        ret train_file(self.model, path, input_size, target_size, epochs, learning_rate)
    }

    pub fn train_text(self, source: string, input_size: int, target_size: int,
                      epochs: int, learning_rate: float): float {
        ret train_text(self.model, source, input_size, target_size, epochs, learning_rate)
    }

    pub fn save(self, path: string): int {
        ret save_model(self.model, path)
    }

    pub fn release(self): int {
        ret release_model(self.model)
    }
}

pub fn create_model(input_size: int, output_size: int): Model {
    ret new Model{model: new_model(input_size, output_size)}
}
